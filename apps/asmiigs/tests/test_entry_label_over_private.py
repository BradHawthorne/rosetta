#!/usr/bin/env python3
"""An ENTRY's label wins over an earlier PROC's private label of the same name.
Ledger ASM-98.

A.U.G/Finder/common.aii, one SEG 'CONTROL':

    COLORMENUDEF PROC EXPORT        ; line 202
             ...
             PushLong #TempRect     ; its own private TempRect
    TempRect dc.w 0,0,0,0           ; line 612, private to COLORMENUDEF
             ENDP
    CardData PROC                   ; line 711
             ENTRY TempRect
    TempRect DS rect                ; line 769, the ENTRY's definition
             ENDP
    MyDrawControl Proc              ; line 1258
             IMPORT TempRect:rect
             sta TempRect.top       ; ...
             PushLong #TempRect

The private label took the raw name first, so the ENTRY's label collided with it
(MULTIDEF, value frozen at the first definition) and MyDrawControl's
`PushLong #TempRect` pushed COLORMENUDEF's private rect -- at its stale pass-1
address -- while its `TempRect.top` stores went to CardData's.  The ENTRY's label
is the definition the name means outside its PROC; the earlier private label
still binds inside its own PROC (its per-PROC alias).

Checks: no MULTIDEF warning; A's `lda Tmp` / `pea |Tmp` keep A's private Tmp
($000D); C's `lda Tmp+2` / `pea |Tmp` reach B's ENTRY Tmp ($0017 / $0015).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SRC = """         MACHINE M65816
         LONGA ON
         LONGI ON
         SEG 'CONTROL'
A        PROC EXPORT
         lda Tmp
         pea |Tmp
         rtl
Pad      dc.w 1,2,3
Tmp      dc.w 0,0,0,0
         ENDP
B        PROC
         ENTRY Tmp
Tmp      ds 8
         ENDP
C        PROC EXPORT
         IMPORT Tmp
         lda Tmp+2
         pea |Tmp
         rtl
         ENDP
         END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    with tempfile.TemporaryDirectory(prefix="asm98_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(a.asmiigs), s, "-o", o], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if r.returncode or not os.path.exists(o):
            print("FAIL: the fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        code = dict(segment_code(o)).get("CONTROL", b"")
    fails = []
    if "MULTIDEF" in r.stderr + r.stdout:
        fails.append("MULTIDEF reported for Tmp")
    want = [(0x00, "AD 0D 00", "A: lda Tmp (A's private Tmp)"),
            (0x03, "F4 0D 00", "A: pea |Tmp (A's private Tmp)"),
            (0x1D, "AD 17 00", "C: lda Tmp+2 (B's ENTRY Tmp)"),
            (0x20, "F4 15 00", "C: pea |Tmp (B's ENTRY Tmp)")]
    for off, hx, what in want:
        got = code[off:off + 3].hex(" ").upper()
        if got != hx:
            fails.append("%s at $%04X should be %s, got %s" % (what, off, hx, got or "nothing"))
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: the ENTRY's label is the name outside its PROC; the private label stays local")
    return 0


if __name__ == "__main__":
    sys.exit(main())
