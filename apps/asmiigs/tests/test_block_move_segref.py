#!/usr/bin/env python3
"""A block move operand can name another segment's address with &SEGREF.  Ledger ASM-88.

deasmiigs names an address in another segment, which has no exported label,
as `&SEGREF(segment, offset)` (DSM-32), and asmiigs reads that form in every
operand.  A block move was the exception.  The parser split `mvn src,dst` at
its FIRST comma, which is the comma inside `&SEGREF(seg,off)`, so
`mvn &SEGREF(driver_data,$0516),$00` became the operands `&SEGREF(driver_data`
and `$0516),$00`, and the line was refused as undefined.  With no way to spell
the instruction, deasmiigs falls back to bytes and loses the record: Apple's
AppleDisk5.25 driver moves status blocks to and from its `driver_data` segment
with `mvn xtra_dstat1,dstat1` and the like.  The split now uses the first
comma outside parentheses and quotes.

The assertions are on the object's records:
  * `mvn &SEGREF(Other,$0002),$00` assembles `54 00 02` with a one-byte
    cINTERSEG, shift -16, for segment Other offset 2 on the source-bank byte;
  * `mvn Local,&SEGREF(Other,$0004)` gets the cINTERSEG on the
    destination-bank byte and a cRELOC on the source-bank byte;
  * `mvn Local,Local`, a plain split, keeps its two cRELOCs.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = (b"\t\tMACHINE\tM65816\n"
       b"Other\t\tPROC\tEXPORT\n"
       b"\t\tDC.W\t0,0,0\n"
       b"\t\tENDP\n"
       b"Code\t\tPROC\tEXPORT\n"
       b"\t\tmvn\t&SEGREF(Other,$0002),$00\n"     # 0: 54 00 02
       b"\t\tmvn\tLocal,&SEGREF(Other,$0004)\n"   # 3: 54 04 Local
       b"\t\tmvn\tLocal,Local\n"                  # 6: 54 Local Local
       b"\t\trts\n"                               # 9
       b"Local\t\tDC.W\t0\n"                      # 10
       b"\t\tENDP\n"
       b"\t\tEND\n")

REC = re.compile(r"\$(?:F5|F6) (cRELOC|cINTERSEG)\s+size=(\d+) shift=(-?\d+) off=\$([0-9A-F]+)"
                 r"(?: val=\$([0-9A-F]+))?(?: seg=(\d+) segoff=\$([0-9A-F]+))?")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180, errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm88_") as td:
        s, o = os.path.join(td, "t.s"), os.path.join(td, "t.omf")
        with open(s, "wb") as fh:
            fh.write(SRC)
        r = run([a.asmiigs, s, "-o", o])
        if r.returncode:
            print("FAIL: assemble\n" + (r.stdout + r.stderr)[-800:])
            return 1
        dump = run([a.dumpiigs, o]).stdout
        m = re.search(r'segment \d+ .*name="Code"(.*?)(?=\n  segment |\Z)', dump, re.S)
        code = m.group(1) if m else ""
        recs = {}
        for g in REC.finditer(code):
            kind, size, shift, off = g.group(1), int(g.group(2)), int(g.group(3)), int(g.group(4), 16)
            recs[off] = (kind, size, shift, g.group(7) and int(g.group(7), 16))
        want = {
            2: ("cINTERSEG", 1, -16, 2),
            4: ("cINTERSEG", 1, -16, 4),
            5: ("cRELOC", 1, -16, None),
            7: ("cRELOC", 1, -16, None),
            8: ("cRELOC", 1, -16, None),
        }
        for off, w in want.items():
            got = recs.get(off)
            if not got or got[:3] != w[:3] or (w[3] is not None and got[3] != w[3]):
                fails.append("record at +%d: want %r, got %r" % (off, w, got))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: &SEGREF block-move operands assemble with their intersegment records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
