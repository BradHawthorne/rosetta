#!/usr/bin/env python3
"""A tool's code must be decoded as the dispatcher enters it.  Ledger DSM-95.

A tool set is a table of `dc.l Proc-1` entries the tool dispatcher RTLs into
after `rep #$30` (tl.asm GluJoin), so every routine it names starts in full
native mode.  deasmiigs seeded nothing from that table: those routines were
reached, if at all, by heuristics that guessed the program's entry state, and
an 8-bit guess over 16-bit code desynchronised the decode -- `lda #DataW`
read as two bytes -- and with it went every relocation and import in the
routine.  Apple's `WindMgr` lost its `StartDrawing` imports that way.

The fixture carries the shapes the corpus exposed, each from Apple source:

  * a call table with four EXPORTed entries and one `ENTRY` that is not
    exported (`ControlMgr`'s `KillControls`): the object has no GLOBAL for
    it, and the table is the only evidence it is code;
  * that entry follows a `brl`, so `Hidden-1` is a `brl`'s last byte rather
    than an `rts` -- the DSM-33 R4 `Entry-1` exemption missed it and the
    `brl` was demoted to `DB`;
  * a native RTS dispatch, `lda >tbl,x / dec a / pha / rts` over `dc.w
    Handler` entries (`FontMgr`'s ChooseFont), which no jump-table pattern
    recognised;
  * a Pascal string whose last characters are a label of their own, named by
    `pea ^NumTxt` (`tl/loading`'s `toolNumTxt`): one `DB "..."` line had no
    place to define it;
  * `plp` restoring widths the decode tracked but never stated
    (`ListMgr`'s `list_init`).

Asserted on the code bytes, every relocation site and every expression
record, and on the DECODE itself.  The first three are not enough: a decode
of `php / sep #$30 / lda #$01 / ldx #$02 / plp` as `lda #$A201 / cop #$28`
reassembles to the same bytes, and in an object this small it keeps every
record too -- the corpus losses came when such a decode ran into one.  The
recovered source is the product, so the instructions are checked as written.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402
from omf_sites import compare, dump_text, expr_records, parse_sites  # noqa: E402

SRC = """         MACHINE 65816
         LONGA ON
         LONGI ON
CallTbl  PROC
         dc.l  5
         dc.l  ToolA-1
         dc.l  ToolB-1
         dc.l  ToolC-1
         dc.l  ToolD-1
         dc.l  Hidden-1
         ENDP

ToolA    PROC
         EXPORT ToolA
         lda   #DataW
         ldx   #^DataW
         jsl   FarFn
         pea   ^NumTxt
         pea   NumTxt
         lda   >NumTxt
         sta   >NumTxt+1
         rtl
MsgTxt   dc.b  14
         dc.b  'Tool needs '
NumTxt   dc.b  '000'
         ENDP

ToolB    PROC
         EXPORT ToolB
         php
         sep   #$30
         LONGA OFF
         LONGI OFF
         lda   #$01
         ldx   #$02
         plp
         LONGA ON
         LONGI ON
         ldy   #$0004
         lda   #DataW2
         jsl   FarFn
         rtl
         ENDP

ToolC    PROC
         EXPORT ToolC
         lda   4,s
         and   #$0003
         asl   a
         tax
         lda   >HTbl,x
         dec   a
         pha
         rts
HTbl     dc.w  H0
         dc.w  H1
         dc.w  H2
         dc.w  H0
H0       rtl
H1       lda   #DataW3
         ldx   #^DataW3
         jsl   FarFn2
         rtl
H2       ldy   #$1234
         jsl   FarFn
         rtl
         ENDP

ToolD    PROC
         EXPORT ToolD
Top      lda   #DataW
         jsl   FarFn
         bcc   Out
         brl   Top
Out      rtl
         ENTRY Hidden
Hidden   lda   #DataW4
         ldx   #^DataW4
         jsl   FarFn2
         rtl
         ENDP
"""


# Each must appear as consecutive instructions in the decompile.
DECODES = [
    ("ToolA entered 16/16", ["lda #DataW", "ldx #^DataW", "jsl >FarFn"]),
    ("ToolB's SEP makes the immediates 8-bit",
     ["php", "sep #$30", "lda #$01", "ldx #$02", "plp"]),
    ("ToolB's PLP restores 16/16", ["plp", "ldy #$0004", "lda #DataW2"]),
    ("ToolC's RTS dispatch decodes", ["and #$0003", "asl a", "tax"]),
    ("ToolC's dispatch ends in an rts", ["dec a", "pha", "rts"]),
    ("ToolC's handler H1 is code", ["lda #DataW3", "ldx #^DataW3", "jsl >FarFn2"]),
    ("ToolC's handler H2 is code", ["ldy #$1234", "jsl >FarFn"]),
    ("ToolD's brl stays an instruction", ["bcc", "brl"]),
    ("the unexported entry is code", ["lda #DataW4", "ldx #^DataW4", "jsl >FarFn2"]),
]


def instructions(text):
    """The decompile as instruction texts: comments, labels and directives
    dropped, operands' internal spacing collapsed."""
    out = []
    for line in text.splitlines():
        line = line.split(";", 1)[0].strip()
        if not line:
            continue
        toks = line.split()
        if not re.fullmatch(r"[a-z]{3}", toks[0]):
            toks = toks[1:]
        if toks and re.fullmatch(r"[a-z]{3}", toks[0]):
            out.append(" ".join(toks))
    return out


def has_run(seq, want):
    for i in range(len(seq) - len(want) + 1):
        if all(seq[i + k] == w or (" " not in w and seq[i + k].split()[0] == w)
               for k, w in enumerate(want)):
            return True
    return False


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()
    bad = []

    def check(label, ok, detail=""):
        print("%s %s%s" % ("PASS" if ok else "FAIL", label,
                           ("\n     " + str(detail)) if detail and not ok else ""))
        if not ok:
            bad.append(label)

    with tempfile.TemporaryDirectory(prefix="dsm95_") as td:
        s, omf = os.path.join(td, "tool.s"), os.path.join(td, "tool.omf")
        back, rt = os.path.join(td, "back.s"), os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        sites = parse_sites(dump_text(args.dumpiigs, omf))
        before = expr_records(omf)
        if len(sites) < 12 or len(before) < 10:
            print("FAIL: the fixture does not carry the records it exists for: "
                  "%d sites, %d expression records" % (len(sites), len(before)))
            return 1

        r = run([args.deasmiigs, omf, "-o", back])
        check("deasmiigs decompiles the object (exit %d)" % r.returncode,
              r.returncode == 0, (r.stdout + r.stderr)[-600:])
        if r.returncode != 0:
            print("\nFAIL: tool_dispatch_roundtrip")
            return 1
        r = run([args.asmiigs, back, "-o", rt])
        check("the decompile reassembles (exit %d)" % r.returncode,
              r.returncode == 0, (r.stdout + r.stderr)[-600:])
        if r.returncode != 0:
            print("\nFAIL: tool_dispatch_roundtrip")
            return 1

        a, b = segment_code(omf), segment_code(rt)
        check("the code bytes survive", a == b,
              [(i, x.hex(), y.hex()) for i, ((_, x), (_, y)) in
               enumerate(zip(a, b)) if x != y])
        correct, missing, added, wrong = compare(
            sites, parse_sites(dump_text(args.dumpiigs, rt)))
        check("every relocation site survives (%d kept)" % len(correct),
              not missing and not added and not wrong,
              "missing %s added %s wrong kind %s" % (sorted(missing),
                                                     sorted(added),
                                                     sorted(wrong)))
        after = expr_records(rt)
        check("%d expression records survive (got %d)" % (len(before), len(after)),
              after == before,
              "\n     ".join("%s  ->  %s" % (x, y) for x, y in
                             zip(before + [None] * (len(after) - len(before)),
                                 after + [None] * (len(before) - len(after)))
                             if x != y))

        text = open(back, encoding="latin-1").read()
        seq = instructions(text)
        for label, want in DECODES:
            check(label, has_run(seq, want),
                  "wanted %s in:\n     %s" % (want, "\n     ".join(seq)))
        check("nothing decodes as cop", not any(x.startswith("cop") for x in seq))
        # `pea ^NumTxt` must name a label the source DEFINES -- not an
        # orphan EQU, and not one hidden inside a string line.
        names = re.findall(r"pea\s+\^(\w+)", text)
        check("the bank word of the string's tail is named", bool(names), text[-400:])
        for n in names:
            check("%s is defined as a label" % n,
                  re.search(r"(?m)^%s\s*(?:$|[a-z]{3}\b)" % re.escape(n), text)
                  is not None)

    print()
    if bad:
        print("FAIL: tool_dispatch_roundtrip - %d assertion(s)" % len(bad))
        return 1
    print("PASS: tool_dispatch_roundtrip")
    return 0


if __name__ == "__main__":
    sys.exit(main())
