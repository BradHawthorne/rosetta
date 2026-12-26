#!/usr/bin/env python3
"""Symbol identity is case-insensitive by default, sensitive on request.

Ledger LNK-13 (linker) and ASM-55 (assembler).

Neither policy is correct on its own, which is why this is a flag and not a
fix:

  * `linkiigs` folded case in `link_symbol_hash_raw` and `find_symbol`, and
    `liblink_archive_find_symbol` folded it too.  So `_Exit` and `_exit` were
    one symbol -- and ORCA's own C library ships both.  Feeding `ORCALib` to
    the linker reported three symbols "defined twice" (`~Format_P`,
    `~Format_X`, `~Scan_p`) that are not duplicates at all.

  * Making it unconditionally sensitive breaks the other direction, and the
    existing `linkiigs_library_archive` fixture is the proof: asmiigs defaults
    to a case-INSENSITIVE symbol table (`options.case_sensitive = false`,
    ORCA/M's `CASE OFF`), so `MAIN START` + `EXPORT main` folds the label into
    the segment name and emits a GEQU spelled `MAIN`.  A sensitive linker will
    not match that against `IMPORT main`, and the link fails with
    "Undefined symbol 'main'" -- from an object the assembler was happy with.

So the linker's policy mirrors the assembler's, and defaults the same way.

ASM-55 is the half without which the flag would be useless: the pending
ENTRY/EXPORT list compared names case-insensitively in both directions
regardless of `-c`, so `EXPORT Val_X` + `EXPORT Val_x` emitted ONE GEQU with
exit 0.  Rosetta could not assemble the very shape the linker flag exists to
handle.

What is asserted, and why each part:

  * under `-c` the assembler emits BOTH exports, with their own values -- a
    value check, because two GEQUs both pointing at offset 0 would satisfy a
    name-only check while still being the same defect;
  * without `-c` it still folds, so the default did not quietly change;
  * `--case-sensitive` links them as two symbols;
  * the DEFAULT link still resolves an `IMPORT main` against an `EXPORT main`
    that the assembler folded to `MAIN` -- the regression that killed the
    unconditional change;
  * a case-only collision (from `-c` or CASE ON) links as two symbols, by
    default (LNK-55: Apple's Loader.a) and under the flag alike, in the same
    object; until LNK-55 the default reported it as "defined twice".  That
    is the ORCALib symptom
    reduced to a fixture, so it is checked here rather than against a licensed
    tree the repository cannot ship.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# Two exports differing only in case, at different offsets so their VALUES
# distinguish them.
PAIR = """        LONGA ON
DEFS    START
        EXPORT Val_X
        EXPORT Val_x
Val_X   DC.W  $1111
Val_x   DC.W  $2222
        END
"""

# The shape that killed the unconditional change: the segment is `MAIN` and the
# label is `main`, so the default (folding) assembler emits `MAIN`.
PROG = """        LONGA ON
MAIN    START
        EXPORT main
main     ENTRY
        LDA   #$0042
        RTL
        END
"""

WRAP = """        LONGA ON
        LONGI ON
start   START
        IMPORT main
        JSL   main
        STP
        END
"""

SYM_RE = re.compile(r"(?:GLOBAL|GEQU)\s+sym=(\S+)\s.*?val=\$([0-9A-Fa-f]+)")


def run(cmd, cwd=None):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace", cwd=cwd)


def syms(dumpiigs, path, cwd):
    out = run([dumpiigs, path], cwd).stdout
    return {n: int(v, 16) for n, v in SYM_RE.findall(out)}


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "linkiigs", "dumpiigs"):
        ap.add_argument("--" + t, required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        for name, src in (("pair", PAIR), ("prog", PROG), ("wrap", WRAP)):
            with open(os.path.join(td, name + ".s"), "w", newline="\n") as fh:
                fh.write(src)

        # --- ASM-55: -c must emit both exports -------------------------------
        r = run([args.asmiigs, "-c", "pair.s", "-o", "pair_cs.omf"], td)
        if r.returncode != 0:
            print("FAIL: the case-sensitive fixture did not assemble\n"
                  + r.stdout + r.stderr)
            return 1
        got = syms(args.dumpiigs, "pair_cs.omf", td)
        if "Val_X" not in got or "Val_x" not in got:
            fails.append("`-c` did not export both `Val_X` and `Val_x`; the "
                         "pending-export list folded case and dropped one "
                         "(ASM-55).  exported: %r" % sorted(got))
        elif got["Val_X"] == got["Val_x"]:
            fails.append("both names were exported but at the same value "
                         "$%06X -- they are still one symbol (ASM-55)"
                         % got["Val_X"])

        # --- the default must still fold -------------------------------------
        r = run([args.asmiigs, "pair.s", "-o", "pair_ci.omf"], td)
        if r.returncode != 0:
            fails.append("the fixture no longer assembles without -c: "
                         + (r.stdout + r.stderr)[-160:])
        else:
            ci = syms(args.dumpiigs, "pair_ci.omf", td)
            if "Val_x" in ci and "Val_X" in ci:
                fails.append("without `-c` the assembler exported both names; "
                             "the DEFAULT is ORCA/M's `CASE OFF` and folding "
                             "is what it is supposed to do.  exported: %r"
                             % sorted(ci))

        # --- LNK-13: --case-sensitive keeps the pair apart --------------------
        r = run([args.linkiigs, "pair_cs.omf", "-o", "pair_cs.lnk",
                 "--case-sensitive"], td)
        if r.returncode != 0:
            fails.append("the case-distinct object did not link under "
                         "--case-sensitive: %s"
                         % (r.stdout + r.stderr).strip()[-160:])
        else:
            linked = syms(args.dumpiigs, "pair_cs.lnk", td)
            if "Val_X" not in linked or "Val_x" not in linked:
                fails.append("--case-sensitive lost one of the pair in the "
                             "linked image; symbols: %r" % sorted(linked))

        # --- and the DEFAULT keeps them apart too (LNK-55) --------------------
        # This is the ORCALib symptom (`~Format_X`/`~Format_x`) as a fixture.
        # Until LNK-55 the default reported it as "defined twice".  A folding
        # assembly never emits two names that differ only in case, so such a
        # pair comes from `-c` or CASE ON, and Apple's LinkIIGS linked one:
        # GS.OS/Loader/Loader.a (CASE ON) defines `load_segment` and
        # `Load_Segment`.  The default now keeps each spelling's own value.
        r = run([args.linkiigs, "pair_cs.omf", "-o", "pair_ci.lnk"], td)
        text = r.stdout + r.stderr
        if r.returncode != 0 or "defined twice" in text:
            fails.append("the default policy did not keep the case-only pair "
                         "apart (LNK-55).  output: %r" % text.strip()[-200:])
        else:
            linked = syms(args.dumpiigs, "pair_ci.lnk", td)
            if ("Val_X" not in linked or "Val_x" not in linked
                    or linked["Val_X"] == linked["Val_x"]):
                fails.append("the default link lost one of the pair or gave "
                             "both one value; symbols: %r" % linked)

        # --- the default link path must still work ---------------------------
        # `EXPORT main` in segment `MAIN` folds to a GEQU named `MAIN`; the
        # reference is `IMPORT main`.  Only the insensitive linker matches them,
        # and this is exactly the case that failed 270/270.
        for name in ("prog", "wrap"):
            r = run([args.asmiigs, name + ".s", "-o", name + ".omf"], td)
            if r.returncode != 0:
                print("FAIL: %s did not assemble\n%s" % (name, r.stdout + r.stderr))
                return 1
        exported = syms(args.dumpiigs, "prog.omf", td)
        if "main" in exported:
            fails.append("the fixture no longer exercises the folded-export "
                         "case: `EXPORT main` emitted `main`, not `MAIN`, so "
                         "the default link below proves nothing")
        r = run([args.linkiigs, "wrap.omf", "prog.omf", "-o", "out.omf"], td)
        if r.returncode != 0:
            fails.append("the DEFAULT link no longer resolves `IMPORT main` "
                         "against a folded `EXPORT main`.  This is the "
                         "regression that killed the unconditional LNK-13 "
                         "change: %s" % (r.stdout + r.stderr).strip()[-160:])

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: case policy is insensitive by default and sensitive on "
          "request, in the assembler and the linker alike")
    return 0


if __name__ == "__main__":
    sys.exit(main())
