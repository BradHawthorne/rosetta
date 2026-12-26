#!/usr/bin/env python3
"""`IF &arg<NE>'' THEN` is "arg is not empty", whatever arg looks like.

Apple's pushword/pushlong (A.U.G/Finder/all.macros, GSToolbox sources) guard the
load of the operand with

    IF &addr<NE>'' THEN
        lda &addr
    ENDIF
    pha

<NE> is the Mac Roman not-equal sign, byte 0xAD (many viewers show it as a hyphen,
which is how audit commit a36d933 misread it and fixed the wrong spelling).  The
idiom is a string inequality: true when the substituted text is not empty.
00cf3e4 (ASM-MACRO-COMPARE) sent any comparison whose token holds a '+' or '-'
to the numeric evaluator, so for `>StrPtr+2<NE>''` the symbol was unknown, the
value 0, and the `lda` was DROPPED: `PushLong >StrPtr` assembled to a bare `pha`
(9 GS/OS toolbox modules, one to three loads each).  The arithmetic path still
has to evaluate `(2+2)=4`, so only a comparison against the EMPTY string is the
emptiness test.

Asserted on a flat binary (ORG $2000), fixture written as Latin-1 with raw 0xAD:
  &p = Lbl+2, >Lbl+2, Lbl, [<Lbl] (indirect, pushlong's ldy/pushword path) -> THEN ($11)
  &p empty                  -> ELSE ($22)
  two operands joined by AND -> each side decides ($33 / $44)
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
\tIF\t&p<NE>'' THEN
\tDC.B\t$11
\tELSE
\tDC.B\t$22
\tENDIF
\tMEND
\tMACRO
\tT2 &p,&q
\tIF\t&p<NE>'' AND &q<NE>'' THEN
\tDC.B\t$33
\tELSE
\tDC.B\t$44
\tENDIF
\tMEND
Tst\tSTART
\tT1 Lbl+2
\tT1 >Lbl+2
\tT1 Lbl
\tT1 [<Lbl]
\tT1
\tT2 Lbl+2,Lbl-1
\tT2 Lbl+2,
Lbl\tDC.B 0
\tEND
"""
# the data bytes come first, Lbl's DC.B 0 last
WANT = bytes([0x11, 0x11, 0x11, 0x11, 0x22, 0x33, 0x44, 0x00])


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "m.asm")
        o = os.path.join(td, "m.bin")
        with open(s, "wb") as fh:
            fh.write(SRC.replace("<NE>", "\xad").encode("latin-1"))
        r = subprocess.run([ASM, s, "--format", "bin", "-o", o],
                           capture_output=True, text=True, errors="replace",
                           timeout=60)
        if r.returncode != 0 or not os.path.exists(o):
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        got = open(o, "rb").read()
    if got != WANT:
        print("FAIL: IF &p<NE>'' did not test for an empty argument")
        print("  want %s" % WANT.hex(" "))
        print("  got  %s" % got.hex(" "))
        return 1
    print("PASS: IF &p<NE>'' is an emptiness test for arithmetic-looking arguments")
    return 0


if __name__ == "__main__":
    sys.exit(main())