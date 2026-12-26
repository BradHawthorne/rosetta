#!/usr/bin/env python3
"""DS of a negative-origin RECORD reserves the field span.

Orchard 6.1 build census, defect L (program plan GSOS61-41).

Tool.Records defines `WindowRecord RECORD -4` and then
`wind ds WindowRecord`. The record name is the origin (`$FFFFFFFC`), so DS
treated that as a byte count and stopped with
`DS count too large or negative: 0xFFFFFFFC`. The same fields with
`RECORD 0` already reserved 6 bytes. The negative form reserves that same
span: end offset minus origin. The name stays the origin.

A real negative count inside an include still fails, and the diagnostic
names that include. The pre-fix line is `Error at line N:` with no path.
"""
from __future__ import annotations

import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\tmachine m65816
Rneg\trecord -4
f1\tds.l 1
f2\tds.w 1
\tendr
Rzero\trecord 0
g1\tds.l 1
g2\tds.w 1
\tendr
Outer\trecord 0
o1\tds Rzero
o2\tds.w 1
\tendr
Main\tproc
\tdc.w $1111
x1\tds Rzero
\tdc.w $2222
\tdc.w Outer.o2
\tdc.w $3333
x2\tds Rneg
\tdc.w $4444
\tdc.w Rneg
\tdc.w Rneg.f2
\tendp
\tend
"""

# Six zero bytes for each record. Rneg's name stays $FFFC; f2 stays 0.
EXPECT = bytes([
    0x11, 0x11,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x22, 0x22,
    0x06, 0x00,
    0x33, 0x33,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x44, 0x44,
    0xFC, 0xFF,
    0x00, 0x00,
])

INC = """\
\tds $FFFFFFFC
"""

MAIN = """\
\tmachine m65816
\tinclude 'neg_count.inc'
Main\tproc
\trtl
\tendp
\tend
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def main():
    if not ASM:
        print("skip: ASMIIGS_BIN required")
        return 77
    import tempfile
    td = tempfile.mkdtemp(prefix="negrec_")
    src = os.path.join(td, "rec2.s")
    obj = os.path.join(td, "rec2.omf")
    with open(src, "w", newline="\n") as f:
        f.write(SRC)
    asm = run([ASM, src, "-o", obj])
    if asm.returncode != 0:
        sys.stderr.write(asm.stderr or asm.stdout or "")
        print("assemble failed")
        return 1
    segs = segment_code(obj)
    body = b""
    for _name, data in segs or []:
        body += data
    if EXPECT not in body:
        print("bytes", body.hex())
        return 1

    inc = os.path.join(td, "neg_count.inc")
    main_s = os.path.join(td, "withinc.s")
    bad = os.path.join(td, "withinc.omf")
    with open(inc, "w", newline="\n") as f:
        f.write(INC)
    with open(main_s, "w", newline="\n") as f:
        f.write(MAIN)
    diag = run([ASM, main_s, "-o", bad, "-I", td])
    err = (diag.stderr or "") + (diag.stdout or "")
    if diag.returncode == 0 or "neg_count.inc" not in err:
        print(err[-800:])
        print(f"include diagnostic rc={diag.returncode}")
        return 1
    if "DS count too large or negative" not in err:
        print(err[-800:])
        return 1
    print(f"ok {len(body)} bytes, include named")
    return 0


if __name__ == "__main__":
    sys.exit(main())
