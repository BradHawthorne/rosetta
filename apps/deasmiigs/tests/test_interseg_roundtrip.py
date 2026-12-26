#!/usr/bin/env python3
"""An intersegment relocation must survive the round trip.  Ledger DSM-32.

This is the defect that row exists for, and it had five reverted attempts.  A
decompile emitted a LITERAL for a cross-segment operand -- right about the value
and silent about the relocation -- so the reassembled object loaded at the wrong
address while its code bytes matched.  Every other round-trip measure in this
tree compares code bytes and could not see it.

The source language was the blocker, not the emitter: an `$E3`/`$F6` INTERSEG
record names a segment and an offset, and the only way source could name another
segment's label was to EXPORT it, which changes what else binds.  `&SEGREF`
closes that gap, and this test is the end-to-end proof.

Asserted on the RECORD, not on the code bytes.  The whole point of DSM-32 is
that code bytes can match while the image is broken, so a byte comparison here
would pass against the defect it exists to catch.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         LDA  >tgt
         RTL
         ENDP
SEGB     PROC
         ENTRY tgt
         DB   $11,$22,$33,$44
tgt      DB   $AA,$BB
         RTL
         ENDP
"""

REC_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
    r"\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def records(dumpiigs, path):
    return sorted(REC_RE.findall(run([dumpiigs, path]).stdout))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "seg.s")
        omf = os.path.join(td, "seg.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        before = records(args.dumpiigs, omf)
        if not before:
            print("FAIL: the fixture object has no INTERSEG record, so it does "
                  "not exercise DSM-32 at all")
            return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        if "&SEGREF(" not in text:
            print("FAIL: the cross-segment operand was not emitted as &SEGREF, "
                  "so the relocation cannot come back (DSM-32)")
            for line in text.splitlines():
                if "lda" in line.lower():
                    print("    " + line.rstrip())
            return 1

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        after = records(args.dumpiigs, rt)

        if before != after:
            print("FAIL: the INTERSEG records changed across the round trip")
            print("  original    %r" % (before,))
            print("  reassembled %r" % (after,))
            return 1

    print("PASS: the intersegment relocation survives the round trip identically")
    return 0


if __name__ == "__main__":
    sys.exit(main())
