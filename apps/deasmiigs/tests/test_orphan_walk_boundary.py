#!/usr/bin/env python3
"""The orphan walk must stop at a segment boundary, like the emitter.  DSM-44.

`emit_orphan_label_equates` simulates the emitter's linear walk to find labels
the emitter will never land on, and emits an EQU for each so the source it
produces defines every name it uses.  The two walks therefore have to land on
the same addresses.

The emitter refuses to decode an instruction ACROSS a segment boundary and
emits its first byte as data instead (ledger DSM-29, so a segment's tail
degrades to data rather than to the next segment's contents).  This walk did
not.  It stepped over the boundary, landed one byte into the next segment, and
marked that address landable -- so a label there got no EQU, the reference to
it had no definition, and deasmiigs refused its own output.

`QDAux/qdaux.asm` was the last module in the toolbox corpus that still refused.
Segment 2 begins at $64; the emitter emits `DB $00` at $63 and resumes at $64,
and this walk decoded two bytes at $63 and landed on $65, where `sub_000065`
lives.  Fixing it took corpus refusals to zero.

The fixture is that shape.  `SEGA` ends with `$03` -- `ORA $nn,S`, which wants
two bytes where one remains -- and `SEGB` begins `AD 34 12`, so `mid` at SEGB
offset 1 is inside that instruction.  Stepping over the boundary lands exactly
on `mid`.

The assertion is that `mid` is DEFINED.  A label the walk believes it lands on
is a label nothing declares.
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
         DB    $EA,$EA,$03
         ENDP
SEGB     PROC
         EXPORT mid
         DB    $AD
mid      DB    $34,$12
         DB    $6B
         ENDP
"""

# `mid` must be declared: an EQU in the forward-reference block, or a label.
DEF_RE = re.compile(r"^mid\s+EQU\s+\$0*1\b|^mid\b(?!\s*$)", re.M)


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "b.s")
        omf = os.path.join(td, "b.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        segs = segment_code(omf)
        if not segs or len(segs) < 3:
            print("FAIL: fixture needs two code segments; got %d"
                  % (len(segs) if segs else 0))
            return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()

        if not DEF_RE.search(text):
            print("FAIL: `mid` is never defined.  The orphan walk decoded "
                  "across the segment boundary and landed on it, so it was "
                  "treated as an address the emitter reaches (DSM-44).")
            for line in text.splitlines():
                if "mid" in line or "DB      $03" in line:
                    print("    " + line.rstrip())
            return 1

        # The emitter's own boundary handling must still be in force: SEGA's
        # trailing $03 is data, not the first byte of an instruction that
        # reaches into SEGB.
        if "DB      $03" not in text:
            print("FAIL: SEGA's trailing $03 was not emitted as data; the "
                  "emitter's segment-boundary guard (DSM-29) is not holding")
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

    print("PASS: the orphan walk stops at the segment boundary and the label "
          "beyond it is defined")
    return 0


if __name__ == "__main__":
    sys.exit(main())
