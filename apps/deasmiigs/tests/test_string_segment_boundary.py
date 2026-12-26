#!/usr/bin/env python3
"""A detected string may not cross a segment boundary.  Ledger DSM-45.

The instruction decoder already refuses to decode across a segment boundary
(DSM-29, so a segment's tail degrades to data rather than to the next segment's
contents), and the byte-run emitter already stops at one.  The string paths did
neither: a run of printable bytes that began near the end of one segment
swallowed the opening bytes of the next, and emitted them inside the wrong
`PROC`.

`QD/cursor.asm` is the real instance.  `InitCursor` is $118..$193 and
`GetItReady` starts at $194; a seven-byte run beginning at $191 carried four of
`GetItReady`'s bytes across, and the two segments came back **128 and 41 bytes
against 124 and 45**.

There are TWO string paths and both needed the stop -- `find_string_at`, and the
fallback high-ASCII scan used when that misses.  Fixing only the first left this
fixture still moving seven bytes, which is how the second surfaced; so the
fixture deliberately exercises the fallback scan.

Asserted on the SEGMENT SIZES.  That is what the defect corrupts: the bytes
themselves are all still present and in order, so a flat comparison of the whole
image can pass while every segment after the first is wrong -- and the linked
image is then built from mis-split PROCs.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "..", "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

# SEGA ends in a run of high-ASCII bytes; SEGB opens with more of them and a
# null, so a scanner that does not stop at the boundary consumes straight on.
SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         DB   $6B
         DB   $C8,$C5,$CC,$CC,$CF
         ENDP
SEGB     PROC
         DB   $A0,$D7,$CF,$D2,$CC,$C4,$00
         RTL
         ENDP
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "str.s")
        omf = os.path.join(td, "str.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1

        a, b = segment_code(omf), segment_code(rt)
        if not a or not b:
            print("FAIL: object unreadable")
            return 1
        before = [(n, len(d)) for n, d in a]
        after = [(n, len(d)) for n, d in b]
        if before != after:
            print("FAIL: segment sizes changed -- a string ran across the "
                  "boundary and its bytes were emitted in the wrong PROC "
                  "(DSM-45)")
            print("  original    %r" % (before,))
            print("  reassembled %r" % (after,))
            return 1
        if [d for _, d in a] != [d for _, d in b]:
            print("FAIL: segment sizes match but the bytes differ")
            return 1

    print("PASS: the string stops at the segment boundary and every segment "
          "round-trips at its own size")
    return 0


if __name__ == "__main__":
    sys.exit(main())
