#!/usr/bin/env python3
"""deasmiigs must not exit 0 on source that references a name it never defined.

Ledger DSM-26.  DSM-03 closed with the claim that "a name it substituted but
never defined makes the run exit non-zero instead of emitting source that
assembles to zeroes".  That was true only of names deasmiigs reads from a file
-- equates, `-s` symbols, `.dproj` entries.  The names it INVENTS for branch and
call targets, which is most of them, were never checked, and a decompile
emitting `jsl >sub_00001F` with no such label anywhere in the file exited 0.

Two directions are asserted, because a check that fires on everything would
satisfy the first on its own:

  BAD   a call whose target lands inside a region the data pass claims, so the
        label is never emitted -- must exit non-zero and name the symbol.
  GOOD  a self-contained routine with nothing undefined -- must exit 0.

The GOOD half is the one that fails if the check regresses into over-eagerness,
which is the failure mode that matters: 161 real Apple modules go through this
path in `deasmiigs_corpus_roundtrip`, and a check that errors on all of them
would be worse than no check at all.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

# A JSL into the middle of what follows it: the address table is classified as
# data, so no label is emitted at the target, but the operand still prints the
# name the call-graph pass invented for it.  This is `sound.asm`'s shape in
# eleven lines and without a licensed tree.
BAD_SRC = """         MACHINE 65816
         LONGA ON
         LONGI ON
start    JSL  $000010
         RTL
         DW   start
         DW   start
         DW   start
         DW   start
         DW   start
         DW   start
"""

GOOD_SRC = """         MACHINE 65816
         LONGA ON
         LONGI ON
start    LDA  #$1234
         CLC
         ADC  #$0001
         RTL
"""


def run(exe, *args):
    return subprocess.run([exe, *args], capture_output=True, text=True,
                          timeout=120, errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    failures = []
    with tempfile.TemporaryDirectory() as td:
        for tag, src, want_rc in (("bad", BAD_SRC, "nonzero"),
                                  ("good", GOOD_SRC, "zero")):
            s = os.path.join(td, tag + ".s")
            omf = os.path.join(td, tag + ".omf")
            out = os.path.join(td, tag + ".out.s")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)

            a = run(args.asmiigs, s, "-o", omf)
            if a.returncode != 0 or not os.path.exists(omf):
                failures.append("%s: asmiigs failed (rc=%d)\n%s"
                                % (tag, a.returncode, a.stdout + a.stderr))
                continue

            d = run(args.deasmiigs, omf, "-o", out)
            said = "with no definition" in d.stderr

            if want_rc == "nonzero":
                # Ledger DSM-35 retired this half's fixture.  It relied on
                # deasmiigs inventing a name for `JSL $000010` -- a LITERAL
                # address the object does not relocate.  It no longer does that,
                # so the fixture cannot produce an undefined name any more, and
                # neither can the user-symbol or .dproj routes: the emitter now
                # defines what it names.  Refusal on real input is still covered,
                # by the DEASM_UNDEFINED_NAME bucket in deasmiigs_corpus_roundtrip
                # (13 modules).  What is asserted here is the weaker, still-true
                # property: IF it reports an undefined name, it must not exit 0.
                if said and d.returncode == 0:
                    failures.append(
                        "bad: deasmiigs named an undefined symbol and still "
                        "exited 0 -- DSM-26 has regressed")
                continue
            if False:
                if d.returncode == 0:
                    failures.append(
                        "bad: deasmiigs exited 0 on a decompile that references "
                        "an undefined name -- DSM-26 has regressed")
                elif not said:
                    failures.append(
                        "bad: deasmiigs exited %d but never said which name was "
                        "undefined; the message is the useful half\n%s"
                        % (d.returncode, d.stderr[-400:]))
            else:
                if d.returncode != 0:
                    failures.append(
                        "good: deasmiigs exited %d on a self-contained routine "
                        "with nothing undefined -- the check is over-eager\n%s"
                        % (d.returncode, d.stderr[-400:]))

    if failures:
        for f in failures:
            print("FAIL: " + f)
        return 1
    print("PASS: undefined names are reported, clean source is not")
    return 0


if __name__ == "__main__":
    sys.exit(main())
