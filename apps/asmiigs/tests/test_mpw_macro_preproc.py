#!/usr/bin/env python3
"""MPW macro preprocessor: `ENDW`, `&MIN`/`&MAX` in SETA, `%binary` literals.  Ledger ASM-118.

GSToolbox/ACE/ace.asm unrolls its compressor and builds its predictor tables in macros, and
Apple's SYSTEM/TOOLS/TOOL029 holds every expansion.  Three gaps in asmiigs's macro preprocessor
each changed those bytes:

  1. `ENDW` closes a WHILE loop (MPW's spelling; asmiigs knew only `ENDWHILE`).  The loop body ran
     once in a macro, and the assembly failed in open code.
         WHILE &bytenumber<=15 DO / ExpandingMan 3,&bytenumber / ... / ENDW
  2. `&MIN(a,b)` and `&MAX(a,b)` in a SETA.  They fell to the variable lookup, missed, and read 0.
         &bb SETA (&max(&IPt-1,1))<<5         Apple: $20
  3. A `%binary` literal in a SETA or a macro IF read 0.
         &phase SETA (&bytenow AND %0000000000001111)
     so every unrolled expansion took phase 0, and `IF ((&bytenow AND %1)=0)` took neither branch.

Checks (each emits the bytes given):
  - a macro `WHILE &n<=3 DO / dc.b &n / ... / ENDW` -> 00 01 02 03;
  - the same loop in open code -> 00 01 02 03;
  - a macro loop calling another macro each pass, closed by ENDW -> 00 01 02 03;
  - the macro loop closed by ENDWHILE -> 00 01 02 03 (unchanged);
  - `SETA (&max(0-1,1))<<5`, `SETA &min(7,3)`, `SETA &max(2,9,4)` -> 20 03 09;
  - with &v = 23: `SETA (&v AND %1111)`, `SETA %101`, `IF ((&v AND %1)=1) THEN DC.B $AA` -> 07 05 AA.

usage: ASMIIGS_BIN=... test_mpw_macro_preproc.py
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

MACRO_LOOP = """\
\tMACHINE\tM65816
\tMACRO
&lab\tInner\t&v
\tdc.b\t&v
\tMEND
\tMACRO
&lab\tOuter
\tLCLA\t&n
&n\tSETA\t0
&lab
\tWHILE &n<=3 DO
\t%s
&n\tSETA &n+1
\t%s
\tMEND
P\tPROC
\tOuter
\tENDP
\tEND
"""
OPEN_LOOP = """\
\tMACHINE\tM65816
\tLCLA\t&n
P\tPROC
&n\tSETA\t0
\tWHILE &n<=3 DO
\tdc.b\t&n
&n\tSETA &n+1
\tENDW
\tENDP
\tEND
"""
MINMAX = """\
\tMACHINE\tM65816
\tMACRO
&lab\tT
\tLCLA\t&a
\tLCLA\t&b
\tLCLA\t&c
&a\tSETA\t(&max(0-1,1))<<5
&b\tSETA\t&min(7,3)
&c\tSETA\t&max(2,9,4)
\tDC.B\t&a, &b, &c
\tMEND
P\tPROC
\tT
\tENDP
\tEND
"""
BINARY = """\
\tMACHINE\tM65816
\tMACRO
&lab\tT\t&v
\tLCLA\t&a
\tLCLA\t&b
&a\tSETA\t(&v AND %0000000000001111)
&b\tSETA\t%101
\tDC.B\t&a, &b
\tIF ((&v AND %0000000000000001)=1) THEN
\tDC.B\t$AA
\tENDIF
\tMEND
P\tPROC
\tT\t23
\tENDP
\tEND
"""
CASES = [
    (MACRO_LOOP % ("dc.b\t&n", "ENDW"), "00010203", "macro loop closed by ENDW"),
    (OPEN_LOOP, "00010203", "open-code loop closed by ENDW"),
    (MACRO_LOOP % ("Inner\t&n", "ENDW"), "00010203", "macro loop calling a macro, closed by ENDW"),
    (MACRO_LOOP % ("dc.b\t&n", "ENDWHILE"), "00010203", "macro loop closed by ENDWHILE"),
    (MINMAX, "200309", "&MAX/&MIN in SETA"),
    (BINARY, "0705aa", "%binary in SETA and a macro IF"),
]


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    fails = 0
    with tempfile.TemporaryDirectory(prefix="mpwpp_") as td:
        for i, (src, want, label) in enumerate(CASES):
            p = os.path.join(td, "w%d.asm" % i)
            with open(p, "w", newline="\n", encoding="ascii") as f:
                f.write(src)
            out = os.path.join(td, "w%d.omf" % i)
            r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
            code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
            ok = code is not None and bytes(code).hex() == want
            print("%s %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else "  got %s want %s\n%s" % (
                bytes(code).hex() if code is not None else None, want, (r.stdout + r.stderr)[-300:])))
            fails += not ok
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
