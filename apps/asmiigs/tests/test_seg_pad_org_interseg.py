#!/usr/bin/env python3
"""A pad ORG at a SEG's end does not move the segment's origin.  Ledger ASM-96.

GQuit closes each code segment with an empty PROC ORG'd at the next
segment's address (`org_dummy_4 proc org b0_obj_pad`).  A pass that emits no
bytes (pass 1, and pass 2's layout-only iterations) kept the segment's
`data_len` at 0, so that ORG looked like the load address of an empty
segment and replaced seg_b0's origin ($8200 -> $8400).  The next iteration
rebased seg_gldr's `jsr moveblock` INTERSEG against it -- target $FFFFFEB7
for a label at seg_b0+$B7 -- and only then reset the origin.  The header
was right and the field was right; the record was not.

Checks: the INTERSEG for `jsr Mover` targets Mover's offset in `hi` ($0004),
and `hi` keeps ORG $8200.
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
         SEG 'lo'
Lo       PROC ORG $6800
         IMPORT Mover
         jsr Mover
         rtl
         ENDP
         SEG 'hi'
HiOrg    PROC ORG $8200
         ENDP
First    PROC
         lda #1
         rts
         ENDP
Mover    PROC EXPORT
         lda #2
         rts
         ENDP
HiPad    PROC ORG $8400
         ENDP
         END
"""


def seg_orgs(path):
    b = open(path, "rb").read()
    out, p = {}, 0
    while p + 44 <= len(b):
        cnt = struct.unpack_from("<I", b, p)[0]
        if cnt == 0:
            break
        org = struct.unpack_from("<I", b, p + 24)[0]
        dn = struct.unpack_from("<H", b, p + 40)[0]
        n = b[p + dn + 10]
        out[b[p + dn + 11:p + dn + 11 + n].decode("latin-1")] = org
        p += cnt
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm96_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([a.asmiigs, s, "-o", o], capture_output=True, text=True,
                           timeout=120, errors="replace")
        if r.returncode:
            print("FAIL: fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        dump = subprocess.run([a.dumpiigs, o], capture_output=True, text=True,
                              timeout=120, errors="replace").stdout
        targets = [int(m.group(1), 16) for m in
                   re.finditer(r"INTERSEG\s.*?(?:target|segoff)=\$([0-9A-F]+)", dump)]
        orgs = seg_orgs(o)
    fails = []
    if targets != [0x0004]:
        fails.append("the INTERSEG for `jsr Mover` should target $0004 (Mover's offset "
                     "in `hi`), got %s" % ["$%X" % t for t in targets])
    if orgs.get("hi") != 0x8200:
        fails.append("segment `hi` should keep ORG $8200, got %r" % (orgs.get("hi"),))
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a pad ORG at a SEG's end leaves the origin INTERSEG targets use")
    return 0


if __name__ == "__main__":
    sys.exit(main())
