#!/usr/bin/env python3
"""Generate Rosetta ORCA syntax compatible macro layer.  Ledger ORCA-01.

WHAT THIS IS
------------
ORCA-dialect source calls the toolbox through macros -- `_NewHandle`, `_BlockMove`
-- that ByteWorks and Apple distribute in `AInclude/M16.*`. Source written against
that interface must keep assembling under Rosetta, so the macro NAMES and their
effect are fixed by compatibility and are not ours to change.

Tool macro call numbers and their dispatch sequence are fixed interface facts:

    _BlockMove   ->   ldx #$2B02
                      jsl $E10000

Other interfaces use a direct JSL, or a JSL followed by an inline selector and
parameter pointer. The debugger NAME interface emits a conditional marker and
label string. These forms are handled explicitly; arbitrary macro bodies are
reported for review. Names, selectors, entry addresses and marker layouts are
facts -- the same reasoning recorded for `sigdb_gen.h` under ledger DOC-14.

WHY IT EXISTS
-------------
Not licensing. Ledger DOC-07 measured the position: of 61 tracked files
mentioning ByteWorks or ORCA, the 27 in shipped source are all *comments*
describing ORCA/M behaviour Rosetta implements for compatibility, and no
ByteWorks code is redistributed.

It exists because five test gates cannot run without ORCA's `AInclude/` present
on disk, which is why CI skips them (ledger TST-14) -- the assembler's only
external oracle and every round-trip quality number the project quotes. A
generated, checked-in layer removes that dependency.

WHAT IT MUST NOT DO
-------------------
Change what any existing source assembles to. The filenames match ORCA's because
`MCOPY M16.Util` has to resolve; the CONTENT is Rosetta's, formatted our way and
annotated, so the two are never mistaken for each other. If a user has ORCA
installed, their files keep working exactly as before -- this layer is an
equivalent on the include path, never a replacement.

The completion test is byte-identical output hashes across the corpus. One macro
expanding differently moves a hash and fails the gate.

USAGE
-----
    python scripts/gen_orca_compat.py --source <AInclude dir> --out stdlib/orca-compat
"""
from __future__ import annotations

import argparse
import os
import re
import sys

MACRO_START = re.compile(r"^\s*MACRO\s*$", re.I)
MACRO_NAME = re.compile(r"^&\w+\s+(_\w+)")
LDX_CALL = re.compile(r"^\s*&?\w*\s*ldx\s+#\$([0-9A-Fa-f]{2,4})\s*$", re.I)
JSL_DISP = re.compile(r"^\s*jsl\s+\$([0-9A-Fa-f]{6})\s*$", re.I)
MEND = re.compile(r"^\s*MEND\s*$", re.I)


def parse_macros(text):
    """[(name, callnum, dispatcher)] for the plain two-instruction tool macros.

    Anything with a different body is reported separately rather than guessed at:
    a macro this cannot read is one a human must look at, not one to approximate.
    """
    simple, complex_ = [], []
    lines = re.split(r"\r\n|\r|\n", text)
    i = 0
    while i < len(lines):
        if not MACRO_START.match(lines[i]):
            i += 1
            continue
        j, name, call, disp, body = i + 1, None, None, None, []
        while j < len(lines) and not MEND.match(lines[j]):
            body.append(lines[j])
            m = MACRO_NAME.match(lines[j])
            if m and not name:
                name = m.group(1)
            m = LDX_CALL.match(lines[j])
            if m and call is None:
                call = int(m.group(1), 16)
            m = JSL_DISP.match(lines[j])
            if m and disp is None:
                disp = int(m.group(1), 16)
            j += 1
        if name:
            if call is not None and disp is not None and len(body) <= 3:
                simple.append((name, call, disp))
            else:
                complex_.append((name, body))
        i = j + 1
    return simple, complex_


def parse_fixed_calls(macros):
    """Reduce direct entry points and inline parameter-block call contracts.

    These are fixed ABI facts in AInclude: a JSL, optionally followed by a
    16-bit function selector and a 32-bit parameter pointer. Reject any extra
    instructions or a parameter expression that is not the declared argument.
    """
    fixed, other = [], []
    for name, body in macros:
        lines = [line.strip() for line in body if line.strip()]
        head = re.fullmatch(r"(&\w+)\s+" + re.escape(name) + r"(?:\s+(&\w+))?", lines[0]) if lines else None
        jump = re.fullmatch(r"&\w+\s+jsl\s+\$([0-9a-f]{6})", lines[1], re.I) if len(lines) >= 2 else None
        if not head or not jump:
            other.append((name, body)); continue
        if len(lines) == 2 and head[2] is None:
            fixed.append((name, None, int(jump[1], 16)))
            continue
        number = re.fullmatch(r'''dc\s+i2(["'])\$([0-9a-f]{1,4})\1''', lines[2], re.I) if len(lines) == 4 else None
        pointer = re.fullmatch(r'''dc\s+i4(["'])(&\w+)\1''', lines[3], re.I) if len(lines) == 4 else None
        if number and pointer and head[2] == pointer[2]:
            fixed.append((name, int(number[2], 16), int(jump[1], 16)))
        else:
            other.append((name, body))
    return fixed, other


HEADER = """; {fname} -- Rosetta ORCA syntax compatible macro layer
; ============================================================================
;
; GENERATED by scripts/gen_orca_compat.py.  Do not edit; regenerate.
;
; ORCA syntax compatible macro definitions so source using these names assembles
; without vendor files.  Not affiliated with or endorsed by Byte Works or Apple.
; It defines the same macro names and effect, because both are fixed by the
; interface. Tool calls load X then use
; a dispatcher; direct entry points use JSL; inline calls append a 16-bit call
; number and a 32-bit parameter-block pointer:
;
;     a tool call IS  ldx #<call number>  /  jsl $E10000
;
; Each entry preserves its documented calling form and dispatcher address.
;
; It is deliberately formatted as Rosetta's own -- this banner, one annotated
; block per tool, call numbers in a fixed column -- so that it is never mistaken
; for a vendor file.  Only the SEMANTICS are required to match, and that is
; verified by assembling the corpus against this layer and requiring
; byte-identical output (ledger ORCA-01).
;
; If ORCA is installed, its files keep working exactly as before.  This is an
; equivalent on the include path, not a replacement.
;
; Tools defined here: {count}
;
; Each entry is annotated with its provenance.  An unmarked tool's call number is
; corroborated by Rosetta's own data/sigdb.tsv; one marked "single-sourced" is
; not in that table, so it rests on this generator alone and is correct only as
; far as the corpus exercises it.
; ============================================================================

"""

NEWLINE = "\n"

# Vendor trailing comments are intentionally discarded so no Byte Works or
# Apple prose is copied into Rosetta.
EQUATE = re.compile(r"^(\w+)\s+(?:GEQU|EQU)\s+([^\s;]+)\s*(?:;.*)?$", re.I)

UNREDUCED_EQU = (
    "; ---------------------------------------------------------------\n"
    "; %d non-constant line(s) omitted (not simple numeric equates).\n"
    "; ---------------------------------------------------------------\n")

EQU_HEADER = """; {fname} -- Rosetta ORCA syntax compatible equates layer
; ============================================================================
;
; GENERATED by scripts/gen_orca_compat.py.  Do not edit; regenerate.
;
; Interface CONSTANTS -- error codes, attribute bits, structure offsets.  A
; constant's name and its value are both the interface's own: `memErr` IS
; $0201, and source written against the toolbox must see that value or it is
; talking about something else.  There is one correct value per name, so this
; is convergence on facts, not derivation of expression.
;
; ORCA syntax compatible constants provided without vendor AInclude/ files --
; installed -- a dependency five test gates would otherwise carry (ledger
; TST-14, ORCA-01).  It is formatted as Rosetta's own so it is never mistaken
; for a vendor file; only the SEMANTICS are required to match, and that is
; verified by assembling the corpus against this layer and requiring
; byte-identical output.
;
; If ORCA is installed, its files keep working exactly as before.
;
; Constants defined here: {count}
; ============================================================================

"""


def parse_equates(text):
    """[(name, value, gloss)], plus the lines this does not reduce.

    A line it cannot read is reported rather than approximated -- the same rule
    the macro parser follows, and for the same reason: a guessed constant is a
    wrong value with no diagnostic.
    """
    out, other = [], []
    for line in re.split(r"\r\n|\r|\n", text):
        if not line.strip() or line.lstrip().startswith(";"):
            continue
        m = EQUATE.match(line)
        if m:
            out.append((m.group(1), m.group(2), ""))
        else:
            other.append(line.rstrip())
    return out, other


MACRO_TMPL = """; {name} -- tool ${call:04X}{note}
         MACRO
&lab     {name}
&lab     ldx   #${call:04X}
         jsl   ${disp:06X}
         MEND

"""

DIRECT_TMPL = """; {name} -- direct entry ${disp:06X}
         MACRO
&lab     {name}
&lab     jsl   ${disp:06X}
         MEND

"""

INLINE_TMPL = """; {name} -- inline call ${call:04X} via ${disp:06X}
         MACRO
&lab     {name} &params
&lab     jsl   ${disp:06X}
         dc    i2'${call:04X}'
         dc    i4'&params'
         MEND

"""

# AInclude/M16.Debug defines the debugger NAME interface: an optional branch
# over a $7771 marker and a Pascal string containing the source label. This
# implementation uses Rosetta's own internal labels; the emitted ABI is fixed.
DEBUG_INTERFACE = """; M16.Debug -- Rosetta ORCA syntax compatible macro layer
; GENERATED by scripts/gen_orca_compat.py. Do not edit; regenerate.
; NAME preserves its label; when DebugSymbols is nonzero it emits a BRL over
; the debugger marker $7771, a one-byte name length, and the label's bytes.

         MACRO
&lab     name
&lab     ANOP
         AIF   DebugSymbols=0,.omit
         BRL   __rosetta_name_end&syscnt
         DC    I2'$7771'
         DC    I1'L:&lab',C'&lab'
__rosetta_name_end&syscnt ANOP
.omit
         MEND
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", required=True, help="ORCA AInclude directory")
    ap.add_argument("--out", required=True, help="output directory")
    ap.add_argument("--only", help="generate just this one file (e.g. M16.Memory)")
    ap.add_argument("--sigdb", default="data/sigdb.tsv",
                    help="owned fact table used to mark each macro's "
                         "verification status in the generated file")
    args = ap.parse_args()

    if not os.path.isdir(args.source):
        print("SKIP: source directory not present: %s" % args.source)
        return 77
    os.makedirs(args.out, exist_ok=True)

    # ORCA splits its includes across AInclude/, AppleUtil/ and m2defs/, and the
    # corpus pulls from more than one: `ace.asm` includes `m16.util2`, which
    # lives in AppleUtil/ and was invisible while only AInclude/ was scanned --
    # ten modules still needed ORCA purely because of that.  Take the sibling
    # directories too when --source points at one of them.
    roots = [os.path.abspath(args.source)]
    parent = os.path.dirname(roots[0].rstrip(os.sep))
    for sib in ("AInclude", "AppleUtil", "m2defs"):
        cand = os.path.join(parent, sib)
        if os.path.isdir(cand) and cand not in roots:
            roots.append(cand)

    def listing():
        for root in roots:
            for name in sorted(os.listdir(root)):
                yield root, name

    owned = {}
    if os.path.exists(args.sigdb):
        for line in open(args.sigdb, encoding="utf-8", errors="replace"):
            if line.startswith("#") or not line.strip():
                continue
            f = line.rstrip("\n").split("\t")
            if len(f) > 4:
                try:
                    owned[f[4].strip().lower()] = int(f[3], 16)
                except ValueError:
                    pass

    made = skipped = 0
    for root, fn in listing():
        if not fn.lower().startswith("m16."):
            continue
        if args.only and fn.lower() != args.only.lower():
            continue
        text = open(os.path.join(root, fn), "rb").read().decode(
            "mac_roman", "replace")
        if fn.lower() == "m16.debug":
            with open(os.path.join(args.out, fn), "w", newline=NEWLINE) as fh:
                fh.write(DEBUG_INTERFACE)
            made += 1
            print("  %-22s NAME debugger marker interface" % fn)
            continue
        simple, complex_ = parse_macros(text)
        fixed, complex_ = parse_fixed_calls(complex_)
        # Emit ONLY files we can actually populate.  A stub that defines nothing
        # is worse than absent: placed ahead of ORCA's real file it SHADOWS it
        # and breaks a user who has ORCA installed, which is the one thing this
        # layer must never do.  A file we cannot reduce is simply left to the
        # vendor.
        if not simple and not fixed:
            continue
        out = [HEADER.format(fname=fn, count=len(simple) + len(fixed))]
        for name, call, disp in sorted(simple, key=lambda x: x[0].lower()):
            # Carry the verification status in the file, not only in a gate's
            # output.  A number our own data/sigdb.tsv corroborates is
            # double-sourced; one it does not is single-sourced -- correct as
            # far as anything here knows, but resting on this generator alone.
            k = name[1:].lower()
            if k in owned and owned[k] == call:
                note = ""
            elif k in owned:
                note = "  ; !! DISAGREES with sigdb.tsv ($%04X)" % owned[k]
            else:
                note = "  (single-sourced: not in sigdb.tsv)"
            out.append(MACRO_TMPL.format(name=name, call=call, disp=disp, note=note))
        for name, call, disp in sorted(fixed, key=lambda x: x[0].lower()):
            template = DIRECT_TMPL if call is None else INLINE_TMPL
            out.append(template.format(name=name, call=call, disp=disp))
        if complex_:
            out.append("; ---------------------------------------------------------------\n"
                       "; %d macro(s) in the vendor file have a body this generator does\n"
                       "; NOT reduce to the two-instruction form, and are therefore NOT\n"
                       "; reproduced here.  They are listed so the gap is visible rather\n"
                       "; than silent; a module needing one still requires ORCA's file.\n"
                       "; ---------------------------------------------------------------\n"
                       % len(complex_))
            for name, _ in complex_:
                out.append(";   %s\n" % name)
        with open(os.path.join(args.out, fn), "w", newline="\n") as fh:
            fh.write("".join(out))
        made += 1
        skipped += len(complex_)
        print("  %-22s %4d tools, %d direct/inline calls (%d not reduced)"
              % (fn, len(simple), len(fixed), len(complex_)))

    # --- equates ---------------------------------------------------------
    # Interface CONSTANTS: `memErr GEQU $0201 ; unable to allocate block`.
    # Name and value are both the interface's own -- `memErr` IS $0201, and
    # source written against the toolbox must see that value or it is talking
    # about something else.  One correct value per name, so this is convergence
    # on facts, exactly as the macros are.
    emade = eskip = 0
    for root, fn in listing():
        if not fn.lower().startswith("e16."):
            continue
        if args.only and fn.lower() != args.only.lower():
            continue
        text = open(os.path.join(root, fn), "rb").read().decode(
            "mac_roman", "replace")
        eqs, other = parse_equates(text)
        if not eqs:
            continue
        width = max(len(n) for n, _, _ in eqs)
        out = [EQU_HEADER.format(fname=fn, count=len(eqs))]
        plain_eqs = sorted(
            [e for e in eqs if re.match(r"^(\$[0-9A-Fa-f]+|\d+|%[01]+)$", e[1])],
            key=lambda x: x[0].lower(),
        )
        expr_eqs = [e for e in eqs if not re.match(r"^(\$[0-9A-Fa-f]+|\d+|%[01]+)$", e[1])]
        for name, val, _gloss in plain_eqs + expr_eqs:
            pad = " " * (width - len(name))
            out.append("%s%s GEQU  %s" % (name, pad, val) + NEWLINE)
        if other:
            out.append(NEWLINE + UNREDUCED_EQU % len(other))
        with open(os.path.join(args.out, fn), "w", newline=NEWLINE) as fh:
            fh.write("".join(out))
        emade += 1
        eskip += len(other)
        print("  %-22s %4d constants (%d not reduced)"
              % (fn, len(eqs), len(other)))

    print("generated %d macro file(s); %d macro(s) left to the vendor file"
          % (made, skipped))
    print("generated %d equate file(s); %d line(s) left to the vendor file"
          % (emade, eskip))
    return 0


if __name__ == "__main__":
    sys.exit(main())
