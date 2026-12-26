#!/usr/bin/env python3
"""An open-code IF / ELSEIF / WHILE reads the symbol the current PROC sees.  Ledger ASM-121.

GSToolbox/Patch/Patch3/Locator.pch gives every PROC its own stack frame (`DefineStack` /
`sizeLocals EndLocals`), then:

        tsc
        if sizeLocals<>0 then
        sec
        sbc #sizeLocals
        tcs
        endif

AcceptRequests has no locals.  `sbc #sizeLocals` encoded 0, but the IF read an earlier PROC's
sizeLocals and kept `sec / sbc #0 / tcs` (and its `clc / adc #0 / tcs` partner) that Apple's
SYSTEM/SYSTEM.SETUP/TOOL.SETUP does not have.  The conditional evaluators built their context
without the PROC scope the operand and directive evaluators carry.

Checks (PROC A `sz equ 6`; PROC P `sz equ 0`, then in P):
  - `DC.B sz` -> 00;
  - `if sz<>0 then / DC.B $EE / endif` emits nothing; `if sz=0 then / DC.B $11 / endif` -> 11;
  - `if sz=6 then / DC.B $EE / elseif sz=0 then / DC.B $22 / endif` -> 22;
  - a counter `n SET 0 / WHILE n<sz+2 / DC.B n / n SET n+1 / ENDWHILE` -> 00 01 (sz is 0 here).

usage: ASMIIGS_BIN=... test_if_proc_local.py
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
A\tPROC
sz\tequ\t6
\tDC.B\tsz
\tENDP
P\tPROC
sz\tequ\t0
\tDC.B\tsz
\tif sz<>0 then
\tDC.B\t$EE
\tendif
\tif sz=0 then
\tDC.B\t$11
\tendif
\tif sz=6 then
\tDC.B\t$EE
\telseif sz=0 then
\tDC.B\t$22
\tendif
n\tSET\t0
\tWHILE n<sz+2
\tDC.B\tn
n\tSET\tn+1
\tENDWHILE
\tENDP
\tEND
"""
WANT = {"A": "06", "P": "0011220001"}


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="ifloc_") as td:
        p = os.path.join(td, "i.asm")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "i.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        got = ({k: bytes(v).hex() for k, v in segment_code(out)}
               if r.returncode == 0 and os.path.exists(out) else {})
        fails = 0
        for seg, want in WANT.items():
            ok = got.get(seg) == want
            print("%s PROC %s: conditionals read the PROC's own sz (%s)%s" % (
                "PASS" if ok else "FAIL", seg, want,
                "" if ok else "  got %s\n%s" % (got.get(seg), (r.stdout + r.stderr)[-300:])))
            fails += not ok
        return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
