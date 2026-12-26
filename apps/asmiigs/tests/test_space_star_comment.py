#!/usr/bin/env python3
"""A blank, then `*` glued to a word, after a complete operand starts a comment.  Ledger ASM-116.

GSToolbox/PrinterDrivers/Epson/epson.asm (and IW/hld.asm, LW/lw.asm), the print-record defaults:

        DC.W -36,-20,752,660 *rPaper         equ  16

Apple's SYSTEM/DRIVERS/EPSON holds 660 ($0294) there.  asmiigs read `660 *rPaper` as 660 times
rPaper (16) and wrote $2940, the only two bytes of EPSON's 21600 that differed.  The TAB form
(`DC.W 36<TAB>*iVRes equ 2`) was already a comment.  Measured over the GS/OS sources, every operand
followed by blanks and a glued `*` is a comment (these three lines; `asl a<TAB>*2` and the like);
a product written with blanks puts a blank on both sides (`equ $100 * 16`).

Checks:
  - `DC.W 1,660 *rPaper equ 16` -> 01 00 94 02;
  - `DC.W $100 * 2` (a blank on both sides) -> 00 02, still a product;
  - `DC.W 3*4` -> 0C 00.

usage: ASMIIGS_BIN=... test_space_star_comment.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\t\tMACHINE\tM65816
rPaper\t\tequ\t16
P\t\tPROC
\t\tDC.W 1,660 *rPaper         equ  16
\t\tDC.W $100 * 2
\t\tDC.W 3*4
\t\tENDP
\t\tEND
"""
WANT = "01009402" "0002" "0c00"


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="spstar_") as td:
        p = os.path.join(td, "s.asm")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "s.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and bytes(code).hex() == WANT
        print("%s blank + glued * ends the operand%s" % ("PASS" if ok else "FAIL", "" if ok else
              "  got %s want %s\n%s" % (bytes(code).hex() if code is not None else None, WANT,
                                        (r.stdout + r.stderr)[-300:])))
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
