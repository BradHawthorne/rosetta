#!/usr/bin/env python3
"""M16.Util2 pushword of an immediate is PEA while LONGA is on.

Orchard 6.1 build census, defect K (program plan GSOS61-35).

Apple's macro takes the PEA path only when the operand starts with '#'
AND S:LONGA is true:

    AIF ("&C"="#").AND.(S:LONGA),.immediate
    lda &SYSOPR
    pha
    ...
    dc  I1'$F4',I2'&REST'

Under LONGA ON that condition was false, so `PushWord #$2018` assembled
as LDA #/PHA (four bytes, and it clobbers A) where the shipped
RESOURCE.MGR has PEA (F4 lo hi). Under LONGA OFF the LDA/PHA path is
the one the macro asks for: PHA then pushes one byte.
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

# The pushword body from ORCA Libraries/AppleUtil/M16.Util2, unchanged.
SRC = """\
\tmachine m65816
\tmacro
&lab\tpushword &SYSOPR
&lab\tANOP
\tAIF C:&SYSOPR=0,.b
\tLCLC &C
&C\tAMID "&SYSOPR",1,1
\tAIF ("&C"="#").AND.(S:LONGA),.immediate
\tlda &SYSOPR
\tpha
\tMEXIT
.b
\tpha
\tMEXIT
.immediate
\tLCLC &REST
\tLCLA &BL
&BL\tASEARCH "&SYSOPR"," ",1
\tAIF &BL>0,.a
&BL\tSETA L:&SYSOPR+1
.a
&REST\tAMID "&SYSOPR",2,&BL-2
\tdc I1'$F4',I2'&REST'
\tMEND
test\tPROC
\tLONGA ON
\tpushword #$2018
\tLONGA OFF
\tpushword #$2018
\tLONGA ON
\tpushword #8
\tpushword $1234
\tpushword
\trtl
\tENDP
\tEND
"""

WANT = bytes.fromhex(
    "F4 18 20"       # PEA #$2018
    "A9 18 48"       # LONGA OFF: LDA #imm8 / PHA
    "F4 08 00"       # PEA #8
    "AD 34 12 48"    # LDA $1234 / PHA  (not an immediate)
    "48"             # pushword with no operand is PHA
    "6B"             # RTL
)


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-pw-") as td:
        src = os.path.join(td, "pw.s")
        omf = os.path.join(td, "pw.omf")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                           text=True, errors="replace", timeout=60)
        text = (r.stdout + r.stderr).strip()
        segs = segment_code(omf) if r.returncode == 0 and os.path.exists(omf) else []
        got = b"".join(chunk for _, chunk in segs) if segs else None
        check("assembles", r.returncode == 0 and got is not None,
              "rc=%d %s" % (r.returncode, text[-300:]))
        check("no warning", "arning" not in text.lower(), text[-300:])
        check("bytes", got == WANT,
              "want %s got %s" % (
                  WANT.hex(" ").upper(),
                  got.hex(" ").upper() if got is not None else "missing"))

    print()
    if failures:
        print("FAIL: pushword_imm - %d assertion(s)" % len(failures))
        return 1
    print("PASS: pushword_imm")
    return 0


if __name__ == "__main__":
    sys.exit(main())
