#!/usr/bin/env python3
"""An orphan EQU must carry a SEGMENT-local address.  Ledger DSM-38.

A branch target that lands inside another instruction cannot be given a label,
so deasmiigs emits it as an equate instead.  The address it used was the
offset in the FLAT image -- every segment concatenated from zero -- while the
branch that references it is reassembled inside a PROC, whose address space
starts at zero again.  For any segment but the first the two differ by that
segment's base, and the branch comes back with a displacement wrong by exactly
that much.  It exits 0.

`MM/peeker.asm` is the real instance: seg2 begins at $10, `recurse_L1` should
equate to $00AE and equated to $00BE, and its three referencing branches each
reassembled +$10.  Three wrong branch destinations in a byte-correct object.

The fixture is that in two segments.  `PAD` is 16 bytes, so the segment after
it starts at flat $10 -- the same shape, with the offset chosen so a stale flat
address cannot coincidentally be right.  In `CODE`:

    offset 0   10 06      BPL to offset 8
    offset 2   EA EA EA   NOP NOP NOP
    offset 5   30 01      BMI to offset 8
    offset 7   AD 34 12   LDA $1234     <- offset 8 is inside this

so the branch target is mid-instruction and must become an equate.  Two
branches reference it, which is what gets it a name rather than a `*+N`
displacement -- a single nearby reference is emitted self-relative and is
correct in either address space, so a one-branch fixture proves nothing.
Before the fix the equate was $0018 and the first branch reassembled as $16
instead of $06.

The byte comparison is the assertion: a flat address for the equate moves the
displacement, and nothing else in this fixture can.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "..", "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
PAD      PROC
         DB    $01,$02,$03,$04,$05,$06,$07,$08
         DB    $09,$0A,$0B,$0C,$0D,$0E,$0F,$10
         ENDP
CODE     PROC
         DB    $10,$06
         DB    $EA,$EA,$EA
         DB    $30,$01
         DB    $AD,$34,$12
         DB    $60
         ENDP
"""

EQU_RE = re.compile(r"^(\S+)\s+EQU\s+\$([0-9A-Fa-f]+)\s*$", re.M)


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "orphan.s")
        omf = os.path.join(td, "orphan.omf")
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

        text = open(out, encoding="utf-8", errors="replace").read()

        # The mid-instruction target must have become an equate, or the fixture
        # is not exercising the path this test exists for and a pass is empty.
        equs = {m.group(1): int(m.group(2), 16) for m in EQU_RE.finditer(text)}
        orphan = {n: v for n, v in equs.items() if v in (0x08, 0x18)}
        if not orphan:
            print("FAIL: no equate for the mid-instruction target; the fixture "
                  "no longer exercises DSM-38.  equates found: %r" % equs)
            return 1
        for n, v in orphan.items():
            if v == 0x18:
                print("FAIL: %s EQU $%04X is the FLAT address; the segment-local "
                      "address is $0008 (DSM-38)" % (n, v))
                return 1

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1

        a, b = segment_code(omf), segment_code(rt)
        if not a or not b:
            print("FAIL: object unreadable")
            return 1
        ca = b"".join(d for _, d in a)
        cb = b"".join(d for _, d in b)
        if ca != cb:
            diffs = [(i, x, y) for i, (x, y) in enumerate(zip(ca, cb)) if x != y]
            print("FAIL: %d code bytes differ after the round trip" % len(diffs))
            for i, x, y in diffs[:8]:
                print("  +%04X  %02X -> %02X" % (i, x, y))
            print("  original    %s" % ca.hex())
            print("  reassembled %s" % cb.hex())
            return 1

    print("PASS: orphan equate is segment-local and the round trip is exact")
    return 0


if __name__ == "__main__":
    sys.exit(main())
