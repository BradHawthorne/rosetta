#!/usr/bin/env python3
"""Under `MSB ON` a character constant in an operand has its high bit set.  Ledger ASM-122.

GSToolbox/Desk/cdamenu.asm says `msb ON`, then:

    @upcase and #$007f
            cmp #'a'
            bcc @1
            cmp #'z'+1
            ...
            lda #' '

Apple's SYSTEM/SYSTEM.SETUP/TOOL.SETUP holds `cmp #$E1`, `cmp #$FB` and `lda #$A0`: 'a', 'z'
and ' ' with bit 7 set ('z'|$80 is $FA, +1).  asmiigs applied MSB ON to DC.B strings and the DCB
fill (ASM-114) but not to a character constant in an expression.

Checks:
  - MSB ON: `lda #'a'` -> A9 E1 00; `cmp #'z'+1` -> C9 FB 00; `DC.W 'AB'` -> C2 C1;
  - MSB OFF afterwards: `lda #'a'` -> A9 61 00;
  - the default (no MSB line): `lda #' '` -> A9 20 00.

usage: ASMIIGS_BIN=... test_msb_char_operand.py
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
\tMACHINE\tM65816
\tLONGA\tON
P\tPROC
\tlda\t#' '
\tmsb\tON
\tlda\t#'a'
\tcmp\t#'z'+1
\tDC.W\t'AB'
\tmsb\tOFF
\tlda\t#'a'
\tENDP
\tEND
"""
WANT = "a92000" "a9e100" "c9fb00" "c2c1" "a96100"


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="msbchr_") as td:
        p = os.path.join(td, "m.asm")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "m.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and bytes(code).hex() == WANT
        print("%s MSB ON sets bit 7 of character constants in operands%s" % (
            "PASS" if ok else "FAIL", "" if ok else "  got %s want %s\n%s" % (
                bytes(code).hex() if code is not None else None, WANT, (r.stdout + r.stderr)[-300:])))
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
