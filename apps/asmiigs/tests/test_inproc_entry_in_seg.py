#!/usr/bin/env python3
"""An in-PROC ENTRY inside a shared SEG names that PROC's label, even when
another PROC's label of the name comes first.  Ledger ASM-102.

GS.OS/OS/SCM/SCM.src, a SEG of many PROCs:

             entry out              ; file scope, line 601
    set_pfx  PROC
    out      ...                    ; line 9617, private
    out80    PROC
             entry out              ; line 14378
    out      ...                    ; line 14393, the routine
    draw_box PROC
             jsr out                ; lines 14466, 14485 (and prompt 14901)

In-PROC ENTRYs were not recorded inside a SEG, so the first label of the name
in a pass (set_pfx's, read before out80's ENTRY in pass 1) counted as the
ENTRY's: draw_box and prompt called set_pfx's private label.

Checks: no MULTIDEF; A's and D's `jsr out` keep their own labels; C's
`jsr out` reaches B's `entry out` label.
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
         ENTRY out
         SEG 'Main'
A        PROC
         jsr out
         nop
out      rts
         ENDP
B        PROC
         entry out
         nop
out      rts
         ENDP
C        PROC
         jsr out
         rts
         ENDP
D        PROC
         jsr out
out      rts
         ENDP
         END
"""
# A $0000: jsr, nop, out $0004.  B $0005: nop, out $0006.  C $0007: jsr, rts.
# D $000B: jsr, out $000E.
WANT = [(0x00, 0x0004, "A's jsr out (A's own label)"),
        (0x07, 0x0006, "C's jsr out (B's entry label)"),
        (0x0B, 0x000E, "D's jsr out (D's own label)")]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    with tempfile.TemporaryDirectory(prefix="asm102_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(a.asmiigs), s, "-o", o], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if r.returncode or not os.path.exists(o):
            print("FAIL: the fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        code = dict(segment_code(o)).get("Main", b"")
    fails = []
    if "MULTIDEF" in r.stderr + r.stdout:
        fails.append("MULTIDEF reported for out")
    for off, tgt, what in WANT:
        got = code[off:off + 3]
        if got != bytes([0x20, tgt & 0xFF, tgt >> 8]):
            fails.append("%s at $%04X should be 20 %02X %02X, got %s"
                         % (what, off, tgt & 0xFF, tgt >> 8, got.hex(" ").upper()))
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: the in-PROC ENTRY in a SEG names its PROC's label")
    return 0


if __name__ == "__main__":
    sys.exit(main())
