#!/usr/bin/env python3
"""Under MSB ON a DCB character fill has its high bit set.  Ledger ASM-114.

GS.OS/SetupFiles/ATResponder/ATResponder.aii:

        msb     on
        dcb.b   58,'L'
        msb     off

Apple's SYSTEM/SYSTEM.SETUP/ATRESPONDER holds 58 bytes of $CC there and asmiigs wrote $4C.  MSB ON
already set the high bit on DC.B strings; the DCB fill took the character's plain value.

Checks:
  - msb on:  `dcb.b 3,'L'` -> CC CC CC;
  - msb off: `dcb.b 3,'L'` -> 4C 4C 4C;
  - msb on:  `dcb.b 2,$4C` (a number, not a character) -> 4C 4C.

usage: ASMIIGS_BIN=... test_dcb_msb_char.py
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
P\t\tPROC
\t\tmsb\ton
\t\tdcb.b\t3,'L'
\t\tmsb\toff
\t\tdcb.b\t3,'L'
\t\tmsb\ton
\t\tdcb.b\t2,$4C
\t\tmsb\toff
\t\tENDP
\t\tEND
"""
WANT = "cccccc" "4c4c4c" "4c4c"


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="dcbmsb_") as td:
        p = os.path.join(td, "m.aii")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "m.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and bytes(code).hex() == WANT
        print("%s DCB character fill honours MSB%s" % ("PASS" if ok else "FAIL", "" if ok else
              "  got %s want %s\n%s" % (bytes(code).hex() if code is not None else None, WANT,
                                        (r.stdout + r.stderr)[-300:])))
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
