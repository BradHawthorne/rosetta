#!/usr/bin/env python3
"""MPW AsmIIGS takes every MVN/MVP operand as an address: `--mv-long-banks`.  Ledger ASM-113.

GSToolbox/Midi/MidiTools/midi.main.aii keeps a block-move template that it copies to direct page
and patches at run time:

        mvp $FF,$FF
        plb
        rtl

Apple's SYSTEM/TOOLS/TOOL032 holds `44 00 00` there, and asmiigs wrote `44 FF FF`, the only two
bytes of TOOL032's 12905 that differed.  AsmIIGS encodes bits 16-23 of each operand, as ORCA/M does
(FSntx.asm MV3, BSHIFT -16).  asmiigs keeps a literal of $FFFF or less as a bank NUMBER: that is
Rosetta's own dialect, which deasmiigs writes (`mvn $E1,$01`).  Every other small literal in the GS/OS
sources is 0 (`mvn 0,0`), which encodes the same either way.  So the MPW rule sits behind
`--mv-long-banks`, which mpwmake passes.

Checks:
  - default: `mvp $FF,$FF` -> 44 FF FF; `mvn $E1,$01` -> 54 01 E1;
  - --mv-long-banks: `mvp $FF,$FF` -> 44 00 00; `mvn $E1,$01` -> 54 00 00;
  - --mv-long-banks: `mvn 0,$E10000` -> 54 E1 00 and `mvn $012000,$E12000` -> 54 E1 01, as before.

usage: ASMIIGS_BIN=... test_mv_long_banks.py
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
\t\tmvp\t$FF,$FF
\t\tmvn\t$E1,$01
\t\tmvn\t0,$E10000
\t\tmvn\t$012000,$E12000
\t\tENDP
\t\tEND
"""
CASES = [
    ([], "44ffff" "5401e1" "54e100" "54e101", "default: small literals are bank numbers"),
    (["--mv-long-banks"], "440000" "540000" "54e100" "54e101", "--mv-long-banks: bits 16-23 of each operand"),
]


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    fails = 0
    with tempfile.TemporaryDirectory(prefix="mvb_") as td:
        p = os.path.join(td, "m.aii")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        for i, (extra, want, label) in enumerate(CASES):
            out = os.path.join(td, "m%d.omf" % i)
            r = subprocess.run([ASM, *extra, p, "-o", out], capture_output=True, text=True, timeout=120)
            code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
            ok = code is not None and bytes(code).hex() == want
            print("%s %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else "  got %s want %s\n%s" % (
                bytes(code).hex() if code is not None else None, want, (r.stdout + r.stderr)[-300:])))
            fails += not ok
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
