#!/usr/bin/env python3
"""`&SEGREF(<segment>, <offset>)` -- an intersegment reference with no export.

Ledger DSM-32.  Its STOP NOTICE asks for exactly one thing: a way for the source
to say "the label at offset M of segment N" WITHOUT making that label globally
visible.  Five attempts to reproduce intersegment relocations without it were
reverted, because the only way the language could name another segment's label
was to export it, and exporting changes what else binds.

The OMF record being reproduced -- `$E3`/`$F6` INTERSEG -- names a segment and
an offset, not a symbol.  The source language was strictly less expressive than
the object format it targets, and this closes that gap.

What is asserted, and why each part:

  * both operand widths produce a real `cINTERSEG` naming the target segment and
    offset -- the 3-byte long form and the 2-byte absolute form take different
    paths through codegen;
  * the target label is NOT exported.  That is the whole point: if `tgt` shows
    up as a GEQU, this is just `ENTRY` with extra syntax and it carries the same
    cost that got attempts 4 and 5 reverted;
  * it links, so the relocation is one the linker accepts;
  * an unknown segment name is REPORTED rather than silently assembled as zero.
    Every silent-zero defect in this ledger (ASM-51, ASM-52) came from a
    reference the assembler could not resolve and did not mention.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

GOOD = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         LDA  >&SEGREF(SEGB,$0004)
         LDA  |&SEGREF(SEGB,$0004)
         RTL
         ENDP
SEGB     PROC
         DB   $11,$22,$33,$44
tgt      DB   $AA,$BB
         ENDP
"""

BAD = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         LDA  >&SEGREF(NoSuchSegment,$0004)
         RTL
         ENDP
"""

LONG_RE = re.compile(r"cINTERSEG\s+size=3\s+shift=0\s+off=\$0*1\s+seg=(\d+)\s+segoff=\$0*4")
ABS_RE = re.compile(r"cINTERSEG\s+size=2\s+shift=0\s+off=\$0*5\s+seg=(\d+)\s+segoff=\$0*4")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "segref.s")
        o = os.path.join(td, "segref.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(GOOD)
        r = run([args.asmiigs, s, "-o", o])
        if r.returncode != 0:
            print("FAIL: &SEGREF did not assemble\n" + r.stdout + r.stderr)
            return 1
        dump = run([args.dumpiigs, o]).stdout

        if not LONG_RE.search(dump):
            fails.append("the 3-byte operand did not produce "
                         "`cINTERSEG size=3 ... segoff=$0004`")
        if not ABS_RE.search(dump):
            fails.append("the 2-byte operand did not produce "
                         "`cINTERSEG size=2 ... segoff=$0004`")
        if "sym=tgt" in dump:
            fails.append("`tgt` was EXPORTED.  &SEGREF exists so that an "
                         "intersegment reference costs no visibility; if it "
                         "exports, it is ENTRY with extra syntax (DSM-32)")

        lk = run([args.linkiigs, o, "-o", os.path.join(td, "segref.lnk")])
        if lk.returncode != 0:
            fails.append("the object did not link: %s"
                         % (lk.stdout + lk.stderr).strip()[:120])

        # An unknown segment must be reported, not silently zeroed.
        s2 = os.path.join(td, "bad.s")
        with open(s2, "w", newline="\n") as fh:
            fh.write(BAD)
        r2 = run([args.asmiigs, s2, "-o", os.path.join(td, "bad.omf")])
        if "NoSuchSegment" not in (r2.stdout + r2.stderr):
            fails.append("an unknown segment name was accepted silently; every "
                         "silent-zero defect here (ASM-51, ASM-52) started that "
                         "way.  output: %r" % (r2.stdout + r2.stderr)[-160:])

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: &SEGREF emits a real intersegment relocation, exports nothing, "
          "links, and reports an unknown segment")
    return 0


if __name__ == "__main__":
    sys.exit(main())
