#!/usr/bin/env python3
"""An INDEXED operand's relocation must survive the round trip.  Ledger DSM-50.

`&SEGREF` closed DSM-32 for the plain absolute modes, and only for those.
`format_operand` asked the object about a relocation in exactly two of its
seventeen addressing-mode cases -- `AM_ABSOLUTE` and `AM_ABSOLUTE_LONG` -- so
`LDA $1234,X` and `LDA >$001234,X` went straight to the literal, with no
`&SEGREF` and no symbol lookup at all.  Every relocation on an indexed operand
was dropped, and the reassembled object held a fixed address where the original
held a patch site.

Indexed absolute is not a corner: `ADB/adb.asm` alone loses one this way, and
across the GS/OS toolbox corpus the four indexed modes account for **244**
relocation sites (5735 kept -> 5979).

Three guards came out of measuring it, and each is in the fixture below:

  * **The target segment must be one the emitter defines.**  Segment 1's content
    is written BEFORE any `PROC` -- asmiigs re-creates it implicitly as `~MAIN`
    -- so `&SEGREF(~MAIN,...)` reassembles cleanly and then fails to LINK with
    `Undefined symbol '~MAIN'`.  Two modules (`StdFile/sf.asm`,
    `MISC.TOOLS/ROMDataMgr.asm`) were lost that way before the guard.  Note
    `~MAIN` is not always empty -- sf's carries 246 bytes -- so a zero-length
    test does not find it.

  * **The stored operand must already equal the target offset.**  Where it does
    not, the object holds a placeholder the linker overwrites; `listmgr`'s
    `upcase` keeps `$FF` in the bank byte of a `size=3` field.  Emitting
    `&SEGREF` there computes the real value, which makes the linked image better
    and the round trip worse -- it breaks code-byte identity, the best-measured
    axis in this tree, for a byte no loaded program ever sees.

  * **The inference half was measured and left out.**  Also letting an indexed
    operand acquire a LABEL (what the plain absolute path does) recovered 293
    sites instead of 244 and made the arbiter worse: linked-identical did not
    move, two modules stopped linking and two gained code differences.  An
    INTERSEG record names its target; a symbol lookup guesses.

Asserted on the RECORD, because that is what the defect destroys: the code bytes
are identical either way, which is exactly why no byte comparison in the tree
could see it.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# Three indexed forms, one per code path: 2-byte absolute,X / absolute,Y and the
# 3-byte long,X.  `tgt` is ENTRY so the reference is genuinely intersegment.
SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         LDA  >tgt,X
         LDA  |tgt,X
         LDA  |tgt,Y
         RTL
         ENDP
SEGB     PROC
         ENTRY tgt
         DB   $11,$22,$33,$44
tgt      DB   $AA,$BB
         RTL
         ENDP
"""

REC_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
    r"\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def records(dumpiigs, path):
    return sorted(REC_RE.findall(run([dumpiigs, path]).stdout))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "idx.s")
        omf = os.path.join(td, "idx.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        before = records(args.dumpiigs, omf)
        if len(before) != 3:
            print("FAIL: the fixture should produce three indexed INTERSEG "
                  "records, got %d -- it no longer exercises DSM-50: %r"
                  % (len(before), before))
            return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        n = text.count("&SEGREF(")
        if n < 3:
            print("FAIL: only %d of 3 indexed operands were emitted as "
                  "&SEGREF, so their relocations cannot come back (DSM-50)" % n)
            for line in text.splitlines():
                if "lda" in line.lower():
                    print("    " + line.rstrip())
            return 1

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n"
                  + r.stdout + r.stderr)
            return 1

        after = records(args.dumpiigs, rt)
        if before != after:
            print("FAIL: the indexed INTERSEG records changed across the round "
                  "trip (DSM-50)")
            print("  original    %r" % (before,))
            print("  reassembled %r" % (after,))
            return 1

        # And it must still LINK.  The ~MAIN guard exists because a decompile
        # that reassembles cleanly can still name a segment the source never
        # defines, which only the linker notices.
        lk = run([args.linkiigs, rt, "-o", os.path.join(td, "back.link")])
        if lk.returncode != 0:
            print("FAIL: the reassembled object did not link: %s"
                  % (lk.stdout + lk.stderr).strip()[-200:])
            return 1

    print("PASS: relocations on indexed operands survive the round trip, and "
          "the result links")
    return 0


if __name__ == "__main__":
    sys.exit(main())
