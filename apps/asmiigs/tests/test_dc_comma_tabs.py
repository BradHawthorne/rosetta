#!/usr/bin/env python3
"""A DC list continues after a comma, whatever blanks follow it.  Ledger ASM-117.

GSToolbox/ACE/ace.asm lays out its default quantizer table in columns:

        DC.W    3,<TAB><TAB>4,<TAB><TAB>5,<TAB><TAB>6, ...

asmiigs took the double TAB as the start of a comment, so each row emitted only its first value.
Apple's SYSTEM/TOOLS/TOOL029 holds every value, and with the rows short every later address moved
(TOOL029 was 2272 bytes against Apple's 9971).  An operand that ends with a comma is not complete;
the next value follows the blanks.

Checks:
  - `DC.W 3,<TAB><TAB>4,<TAB><TAB>5` -> 03 00 04 00 05 00;
  - `DC.W 6,<TAB>7` -> 06 00 07 00;
  - `DC.W 8<TAB><TAB>9 comment` -> 08 00 (a double TAB after a complete term is still a comment).

usage: ASMIIGS_BIN=... test_dc_comma_tabs.py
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

SRC = (
    "\t\tMACHINE\tM65816\n"
    "P\t\tPROC\n"
    "\tDC.W\t3,\t\t4,\t\t5\n"
    "\tDC.W\t6,\t7\n"
    "\tDC.W\t8\t\t9 comment\n"
    "\t\tENDP\n"
    "\t\tEND\n"
)
WANT = "030004000500" "06000700" "0800"


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="dctabs_") as td:
        p = os.path.join(td, "d.asm")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "d.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and bytes(code).hex() == WANT
        print("%s DC list continues after a comma and TABs%s" % ("PASS" if ok else "FAIL", "" if ok else
              "  got %s want %s\n%s" % (bytes(code).hex() if code is not None else None, WANT,
                                        (r.stdout + r.stderr)[-300:])))
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
