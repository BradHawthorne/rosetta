#!/usr/bin/env python3
"""MPW macro function &DEFAULT(value,fallback): `value`, or `fallback` when value is empty.

First-principles unit A2 (gsos61 blocker register; files DialogMgr/special.macros, LineEdit/lineeditproc.asm, Patch3/DialogMgr.pch).

Semantics are DERIVED FROM USAGE (no available manual lists the function): every user writes
    &SL setc &DEFAULT(&SizeLocals,'0')
in a macro with an optional second parameter, and calls it with and without that parameter.  Unknown, the function stayed as text
(`&DEFAULT(SizeLocals,'0')`), the assembler read it as an external symbol, and `sbc #&SL` / `input equ &SL+3` came out wrong.

usage: ASMIIGS_BIN=... test_macro_default_function.py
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
\tmachine m65816
SizeLocals\tequ 6
\tmacro
&lab\tlink &SizeInput,&SizeLocals
\tlclc &SL
&SL\tsetc &DEFAULT(&SizeLocals,'0')
\tdc.w &SL+3
\tdc.w &SL
\tmend
p\tproc
\tlink 10,SizeLocals
\tlink 10
\tlink 10,4
\trts
\tendp
\tend
"""
# (6+3, 6) then (0+3, 0) then (4+3, 4): little-endian words
WANT = bytes([9, 0, 6, 0, 3, 0, 0, 0, 7, 0, 4, 0, 0x60])


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="deflt_") as td:
        p = os.path.join(td, "d.aii")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "d.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = {n: bytes(d) for n, d in segment_code(out)} if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and code.get("p") == WANT and "Unresolved" not in (r.stdout + r.stderr)
        print("%s &DEFAULT picks the argument when present and the fallback when omitted%s" % (
            "PASS" if ok else "FAIL", "" if ok else "\n  rc=%d code=%r\n%s" % (r.returncode, code, (r.stdout + r.stderr)[:400])))
    print("\n%s: asmiigs_macro_default_function" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())