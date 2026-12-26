#!/usr/bin/env python3
"""A PROC of an ENTRY name defines it; a later same-named label in another PROC
stays local.  Ledger ASM-100.

GS.OS/FSTs/ProDOS/ProDOS.FST:

             ENTRY get_time              ; file scope, line 329
    pack_time PROC
             jsr get_time                ; line 1817
             EXPORT get_time
    get_time PROC                        ; line 2079, the routine
    fst_specific PROC
             beq get_time                ; line 20977, local
    get_time ...                         ; line 21033, private label

The PROC line never recorded itself as the name's definition for the pass, so
fst_specific's private label counted as "the ENTRY's label", collided
(MULTIDEF), and repointed the symbol into fst_specific: pack_time's
`jsr get_time` was `cINTERSEG seg=fst_specific segoff=$0040`.

Checks: no MULTIDEF; Caller's `jsr Tick` relocates to segment Tick offset 0;
Other's `beq Tick` reaches Other's own label.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE M65816
         LONGA ON
         LONGI ON
         ENTRY Tick
Caller   PROC
         jsr Tick
         rts
         ENDP
         EXPORT Tick
Tick     PROC
         lda #0
         rts
         ENDP
Other    PROC
         nop
         nop
         beq Tick
         rts
Tick     rts
         ENDP
         END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    with tempfile.TemporaryDirectory(prefix="asm100_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(a.asmiigs), s, "-o", o], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if r.returncode or not os.path.exists(o):
            print("FAIL: the fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        segs = dict(segment_code(o))
        dump = subprocess.run([os.path.abspath(a.dumpiigs), o], capture_output=True,
                              text=True, timeout=120, errors="replace").stdout
    fails = []
    if "MULTIDEF" in r.stderr + r.stdout:
        fails.append("MULTIDEF reported for Tick")
    # Segment numbers in OMF are 1-based in load order: ~MAIN 1, Caller 2, Tick 3, Other 4.
    m = re.search(r'name="Caller"(.*?)(?=^\s*segment |\Z)', dump, re.S | re.M)
    rel = re.search(r"cINTERSEG\s+size=2 shift=0 off=\$0001 seg=(\d+) segoff=\$([0-9A-F]+)",
                    m.group(1) if m else "")
    if not rel or (int(rel.group(1)), int(rel.group(2), 16)) != (3, 0):
        fails.append("Caller's `jsr Tick` should be cINTERSEG seg=3 (Tick) segoff=$0000, got %s"
                     % (rel.group(0) if rel else "no INTERSEG at $0001"))
    other = segs.get("Other", b"")
    if other[2:4] != bytes([0xF0, 0x01]):
        fails.append("Other's `beq Tick` should be F0 01 (its own label), got %s" % other[2:4].hex(" "))
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: the PROC defines the ENTRY name; a later same-named label stays local")
    return 0


if __name__ == "__main__":
    sys.exit(main())
