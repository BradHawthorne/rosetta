#!/usr/bin/env python3
"""An ORG value below an ORG'd segment's start is an offset from it.  Ledger ASM-97.

BASIC.SYSTEM/BLaunch.aii, inside `BLaunch PROC org $2000`:

    ldx  #endmove           ;address of DOIT in memory
    ...
    mvn  0,0                ;move main routines down in memory
    org  $2020-BLaunch      ;offset to $2020 for .SYSTEM filename
endmove equ *

`endmove` is the source address of the `mvn` that moves the Launcher module,
whose bytes follow this segment, so the segment must run to $2020 and endmove
must be $2020.  asmiigs refused the operand (`$2020-BLaunch`: its relocatable
terms neither cancel nor leave one address).  An ORG needs only a value; a
value below the segment start has no other meaning (no byte lies there), and
the bytes up to the offset are zeros, as the SEG pad idiom's are.

Checks: the fixture assembles; segment `Mover` has ORG $2000 and length $20;
`ldx #endmove` holds $2020 and relocates to offset $0020.
"""
from __future__ import annotations

import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile

SRC = """         MACHINE M65816
         LONGA ON
         LONGI ON
Mover    PROC ORG $2000
         ldx #endmove
         ldy #$0900
         lda #$00FF
         mvn 0,0
         ORG $2020-Mover
endmove  equ *
         ENDP
Body     PROC
         rts
         ENDP
         END
"""


def segs(path):
    b = open(path, "rb").read()
    out, p = {}, 0
    while p + 44 <= len(b):
        cnt = struct.unpack_from("<I", b, p)[0]
        if cnt == 0:
            break
        length = struct.unpack_from("<I", b, p + 8)[0]
        org = struct.unpack_from("<I", b, p + 24)[0]
        dn = struct.unpack_from("<H", b, p + 40)[0]
        n = b[p + dn + 10]
        out[b[p + dn + 11:p + dn + 11 + n].decode("latin-1")] = (org, length)
        p += cnt
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    with tempfile.TemporaryDirectory(prefix="asm97_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([a.asmiigs, s, "-o", o], capture_output=True, text=True,
                           timeout=120, errors="replace")
        if r.returncode or not os.path.exists(o):
            print("FAIL: the fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        sg = segs(o)
        code = dict(segment_code(o)).get("Mover", b"")
        dump = subprocess.run([a.dumpiigs, o], capture_output=True, text=True,
                              timeout=120, errors="replace").stdout
    fails = []
    if sg.get("Mover") != (0x2000, 0x20):
        fails.append("segment Mover should be ORG $2000 length $20, got %r" % (sg.get("Mover"),))
    if code[:3] != bytes([0xA2, 0x20, 0x20]):
        fails.append("`ldx #endmove` should be A2 20 20, got %s" % code[:3].hex(" "))
    if not re.search(r"RELOC\s+size=2 shift=0 off=\$0+1 val=\$0+20\b", dump):
        fails.append("`ldx #endmove` should relocate to offset $0020")
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: an ORG below the segment start is an offset from it, padded with zeros")
    return 0


if __name__ == "__main__":
    sys.exit(main())
