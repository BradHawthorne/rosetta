#!/usr/bin/env python3
"""On a width tie, the reading that covers FEWER labels wins.  Ledger DSM-42.

DSM-27 decides an ambiguous immediate's width by asking which reading survives
longer before covering one of the object's labels -- a label is an instruction
boundary, so a width that straddles one is contradicted.  Comparing only the
DEPTH of the first straddle ties whenever both readings cover the same label,
and there is a shape where that always happens: a label on the immediate's own
OPERAND byte, which every width straddles.  Self-modifying code makes exactly
that shape, by storing into an operand.

`QDAux/qdaux.asm` is the real instance, and Apple's source is the oracle:

    Version
            lda #QDAuxVersion       ; three bytes -- a 16-bit immediate
            Export QDAuxStatus
    QDAuxStatus sta 7,s             ; therefore at offset 3

`sub_000065` -- an invented name for an SMC target -- sits at offset 1, inside
the immediate under either width.  Both readings straddled it at depth 0, the
tie-break had nothing to say, and the 8-bit reading won: `lda #$05`, then
`ora $83,S` covering `QDAuxStatus` at offset 3, and every following instruction
misaligned by one byte.  Counting separates them -- 8-bit covers two labels,
16-bit covers one.

The fixture is that shape in raw bytes, because a label cannot be written
mid-instruction in source:

    00  A9        LDA #
    01  05 03     <- `midop` is here, inside the immediate either way
    03  83 07     <- `tgt2`, which only the 8-bit reading straddles
    05  6B        RTL

Read 16-bit (correct) that is `lda #$0305` / `tgt2 sta $07,S` / `rtl`.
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
SEGA     PROC
         EXPORT midop
         EXPORT tgt2
         DB    $A9
midop    DB    $05,$03
tgt2     DB    $83,$07
         DB    $6B
         ENDP
"""

WIDE_RE = re.compile(r"lda\s+#\$0305", re.I)
TGT_RE = re.compile(r"^tgt2\s+sta\s+\$07,S", re.I | re.M)


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "w.s")
        omf = os.path.join(td, "w.omf")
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

        if not WIDE_RE.search(text):
            print("FAIL: the immediate was not read 16-bit.  Both widths cover "
                  "`midop` at offset 1, so the depths tie; only counting the "
                  "labels each covers separates them (DSM-42).")
            for line in text.splitlines():
                if "lda" in line.lower() or "ora" in line.lower():
                    print("    " + line.rstrip())
            return 1

        if not TGT_RE.search(text):
            print("FAIL: `tgt2` is not a label on `sta $07,S`; the walk is "
                  "still straddling it")
            for line in text.splitlines():
                if "tgt2" in line:
                    print("    " + line.rstrip())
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
            print("FAIL: code bytes differ after the round trip")
            print("  original    %s" % ca.hex())
            print("  reassembled %s" % cb.hex())
            return 1

    print("PASS: the width tie is broken by straddle count and the round trip "
          "is exact")
    return 0


if __name__ == "__main__":
    sys.exit(main())
