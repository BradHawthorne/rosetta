#!/usr/bin/env python3
"""MOD in a macro IF condition.

GS.OS `Stack_Cleanup &param_bytes` (Loader.Macros) is

    IF &s2i(&param_bytes)>4 OR (&s2i(&param_bytes) MOD 2)<>0 then
        tsc / clc / adc #&param_bytes-2 / tcs
    ELSE  ... pla loop

The macro preprocessor's expression evaluator had no MOD, so `(2 MOD 2)`
stopped after the `2` and `2<>0` was TRUE: the macro emitted a seven-byte
stack adjust of zero for every two-byte cleanup (GS.OS Loader.a, seven sites,
+7 bytes each).  The assembler's own expression parser has had MOD since
ASM-24.  Introduced visibly at d8b2a9f, which made macro conditions evaluate
their full text; before that the first comparison alone (2>4, false) decided.

Asserted against the semantics (ORCA/MPW, MOD is multiplicative):
  p=2: even and <=4 -> ELSE;   p=3: odd -> THEN;   p=6: >4 -> THEN.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\tORG\t$2000
\tMACRO
\tT1 &p
\tIF\t&s2i(&p)>4 OR (&s2i(&p) MOD 2)<>0 then
\tDC.B\t$11
\tELSE
\tDC.B\t$22
\tENDIF
\tMEND
\tMACRO
\tT2 &p
\tIF\t(&s2i(&p) MOD 2)<>0 then
\tDC.B\t$11
\tELSE
\tDC.B\t$22
\tENDIF
\tMEND
\tMACRO
\tT3 &p
\tIF\t(&s2i(&p) MOD 2)=0 then
\tDC.B\t$33
\tELSE
\tDC.B\t$44
\tENDIF
\tMEND
Tst\tSTART
\tT1 2
\tT1 3
\tT1 6
\tT2 2
\tT2 3
\tT3 2
\tT3 3
\tEND
"""
WANT = bytes([0x22, 0x11, 0x11, 0x22, 0x11, 0x33, 0x44])


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "m.asm")
        o = os.path.join(td, "m.bin")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, s, "--format", "bin", "-o", o],
                           capture_output=True, text=True, errors="replace",
                           timeout=60)
        if r.returncode != 0 or not os.path.exists(o):
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        got = open(o, "rb").read()
    if got != WANT:
        print("FAIL: macro IF with MOD took the wrong branch")
        print("  want %s" % WANT.hex(" "))
        print("  got  %s" % got.hex(" "))
        return 1
    print("PASS: MOD is evaluated in macro IF conditions")
    return 0


if __name__ == "__main__":
    sys.exit(main())