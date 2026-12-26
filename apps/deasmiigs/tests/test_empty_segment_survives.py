#!/usr/bin/env python3
"""An object of nothing but empty segments keeps them all.  Ledger DSM-47.

`load_omf` computed the total size of every segment's data and returned early
when it was zero -- before the segment-boundary analysis.  So an object that is
nothing but named, zero-length segments arrived at the emitter with no structure
at all: no boundaries, no PROCs, and it came back with FEWER SEGMENTS than it
went in with.

Segment numbers are what every INTERSEG record is written against (DSM-37), so
losing one is not cosmetic.  It hid because the code bytes compare identical --
there are none -- and because both round-trip harnesses count this under a
bucket named UNREADABLE, whose actual condition is `len(a) != len(b)`: a
different SEGMENT COUNT, not an object they failed to parse.

`ControlMgr/DummyDrag.asm` (`~MAIN` + `WindDragRect`) and `VideoMix/Equates.asm`
(`~MAIN` + `Equates`) are the two real instances, and this fixture is their
shape in five lines.

Asserted on the segment NAMES, not just the count: a PROC emitted under the
wrong name would keep the count right and still renumber everything an INTERSEG
record points at.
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

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
WindDragRect PROC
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
        s = os.path.join(td, "empty.s")
        omf = os.path.join(td, "empty.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        a = segment_code(omf)
        before = [n for n, _ in a] if a else []
        if len(before) < 2 or all(len(d) for _, d in a):
            print("FAIL: the fixture is no longer an all-empty multi-segment "
                  "object, so it does not exercise DSM-47.  segments: %r"
                  % ([(n, len(d)) for n, d in a] if a else None))
            return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1

        b = segment_code(rt)
        after = [n for n, _ in b] if b else []
        if before != after:
            print("FAIL: the segments did not survive the round trip (DSM-47).")
            print("  original    %r" % (before,))
            print("  reassembled %r" % (after,))
            print("  Segment numbers are what INTERSEG records are written "
                  "against, so a dropped segment renumbers every one of them.")
            return 1

    print("PASS: every empty segment survives the round trip, by name and "
          "position")
    return 0


if __name__ == "__main__":
    sys.exit(main())
