#!/usr/bin/env python3
"""Under `BLANKS OFF` a blank ends the operand.  Ledger ASM-120.

GSToolbox/NoteSynth/ns.equ opens with `Blanks off`, then:

    cubbyhole equ $E11DC4                   ;12 bytes of my own, forever
    myram_ptr      equ cubbyhole   * 3 byte pointer to my ram area
    myflags        equ cubbyhole+3 * 1 byte with 2 flags:

Apple's SYSTEM/TOOLS/TOOL025 addresses myram_ptr as $E11DC4: the operand ends at the blank and
`* 3 byte pointer ...` is a comment.  asmiigs read cubbyhole*3.  MPW's switch is per source, and
its default is ON (blanks allowed): GSToolbox/ACE/ace.asm sets nothing and Apple's TOOL029 holds
`DC.W 3,<TAB><TAB>4,...` as one list (ASM-117).

Checks:
  - BLANKS OFF: `x equ base   * 3 byte pointer` -> base; `y equ base+3 * 1 byte` -> base+3;
    `DC.W 5 6` -> 05 00 (the 6 is comment); `DC.B 'a b'` -> 61 20 62 (blanks in quotes stay);
  - BLANKS ON afterwards: `DC.W $10 * 2` -> 20 00 (a product again);
  - no BLANKS line: `DC.W 3,<TAB><TAB>4` -> 03 00 04 00.

usage: ASMIIGS_BIN=... test_blanks_off.py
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

OFF = """\
\tMACHINE\tM65816
\tBlanks off
base\tequ\t$1DC4
x\tequ\tbase   * 3 byte pointer to my ram area
y\tequ\tbase+3 * 1 byte with 2 flags:
P\tPROC
\tDC.W\tx, y
\tDC.W\t5 6
\tDC.B\t'a b'
\tBLANKS ON
\tDC.W\t$10 * 2
\tENDP
\tEND
"""
DEFAULT = """\
\tMACHINE\tM65816
P\tPROC
\tDC.W\t3,\t\t4
\tENDP
\tEND
"""
CASES = [
    (OFF, "c41dc71d" "0500" "612062" "2000", "BLANKS OFF ends operands at a blank; BLANKS ON restores"),
    (DEFAULT, "03000400", "default (no BLANKS line) keeps blanks after a comma"),
]


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    fails = 0
    with tempfile.TemporaryDirectory(prefix="blanks_") as td:
        for i, (src, want, label) in enumerate(CASES):
            p = os.path.join(td, "b%d.asm" % i)
            with open(p, "w", newline="\n", encoding="ascii") as f:
                f.write(src)
            out = os.path.join(td, "b%d.omf" % i)
            r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
            code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
            ok = code is not None and bytes(code).hex() == want
            print("%s %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else "  got %s want %s\n%s" % (
                bytes(code).hex() if code is not None else None, want, (r.stdout + r.stderr)[-300:])))
            fails += not ok
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
