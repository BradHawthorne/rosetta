#!/usr/bin/env python3
"""`name EQU *-3` is a relocatable address, like `name EQU *`.  Ledger ASM-115.

GS.OS/SetupFiles/ATResponder/ATResponder.aii patches the operand of a JML it has just assembled:

        jmp     >$FFFFFF
RegCompl equ    *-3                 ; the JML's address field
        ...
        sta     RegCompl            ; (in the main code)

Apple's SYSTEM/SYSTEM.SETUP/ATRESPONDER relocates all eight such stores; asmiigs relocated none.  The
evaluator made a bare `*` relocatable, but `*-3` fell through as a constant.  Where the value is
below $100 the store also shrank to direct page (`85 09`).  `*-label` stays an absolute distance.

Checks, on `sta A1` / `sta A2` / `lda #A3` with A1 equ *-3, A2 equ *+1, A3 equ *-P (P the PROC):
  - `sta A1` assembles 8D 0A 00 (absolute, not direct page) with a 2-byte relocation at offset 1;
  - `sta A2` assembles 8D 0E 00 with a relocation at offset 4;
  - `lda #A3` (a distance) gets no relocation.

usage: ASMIIGS_BIN=... DUMPIIGS_BIN=... test_equ_star_offset_reloc.py
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")

SRC = """\
\t\tMACHINE\tM65816
P\t\tPROC
\t\tlonga\ton
\t\tsta\tA1
\t\tsta\tA2
\t\tlda\t#A3
\t\tjmp\t>$FFFFFF
A1\t\tequ\t*-3
A2\t\tequ\t*+1
A3\t\tequ\t*-P
\t\tnop
\t\trtl
\t\tENDP
\t\tEND
"""
# 0: 8D 0A 00   3: 8D 0E 00   6: A9 0D 00   9: 5C FF FF FF   D: EA   E: 6B
WANT = "8d0a00" "8d0e00" "a90d00" "5cffffff" "ea" "6b"


def main():
    if not ASM or not os.path.exists(ASM) or not DUMP or not os.path.exists(DUMP):
        print("SKIP: ASMIIGS_BIN or DUMPIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory(prefix="equstar_") as td:
        p = os.path.join(td, "e.aii")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "e.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
        if code is None or bytes(code).hex() != WANT:
            fails.append("code %s, want %s %s" % (bytes(code).hex() if code is not None else None, WANT,
                                                  (r.stdout + r.stderr)[-200:]))
        d = subprocess.run([DUMP, out], capture_output=True, text=True, timeout=60).stdout if code else ""
        offs = sorted(int(m, 16) for m in re.findall(r"cRELOC\s+size=2\s+shift=0\s+off=\$([0-9A-Fa-f]+)", d))
        if offs != [1, 4]:
            fails.append("2-byte relocations at %s, want [1, 4]\n%s" % (offs, d))
    for f in fails:
        print("FAIL", f)
    if not fails:
        print("PASS EQU *-3 / *+1 relocate; *-P does not")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
