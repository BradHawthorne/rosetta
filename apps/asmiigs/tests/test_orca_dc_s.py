#!/usr/bin/env python3
"""ORCA `dc s1'..'`..`dc s4'..'` soft references.  Ledger ASM-225.

Asm65816 2.1.0 sends DC type S to SDCAD (an address constant, 1-4 bytes) and, when
the FIRST item of a DC line is S, FKeep SKEXP writes the label names of that line's
expressions as weak references ($82) instead of $83; displacements ($87) stay.
asmiigs refused `S` with a size digit.  A bare `S'..'` stays Rosetta's Pascal
string (owner-reserved).  Only an ORCA/APW object can carry a weak reference.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        n = [0]

        def assemble(body, orca=True):
            n[0] += 1
            src, obj = os.path.join(tmp, "t%d.asm" % n[0]), os.path.join(tmp, "t%d.omf" % n[0])
            with open(src, "w", newline="\n") as f:
                f.write("main     start\n" + body + "         end\n")
            r = run([a.asmiigs] + (["--dialect-orca"] if orca else []) + [src, "-o", obj])
            d = open(obj, "rb").read() if r.returncode == 0 and os.path.exists(obj) else b""
            return r, d

        def out(r):
            return (r.stdout + r.stderr).strip()[:200]

        r, d = assemble("         dc    s4'ext'\n")
        check(r.returncode == 0 and b"\xeb\x04\x82\x03ext\x00" in d,
              "dc s4'ext' is a 4-byte expression with a weak label", out(r) or d.hex())
        check(r.returncode == 0 and b"\x83\x03ext" not in d, "dc s4'ext' writes no strong reference", d.hex())

        r, d = assemble("         dc    s'ext'\n")
        check(r.returncode == 0 and b"\x03ext" in d and b"\x82\x03ext" not in d,
              "bare dc s'ext' stays a Pascal string", out(r) or d.hex())

        r, d = assemble("         dc    s2'e1',i2'e2'\n")
        check(r.returncode == 0 and b"\xeb\x02\x82\x02e1\x00" in d and b"\xeb\x02\x82\x02e2\x00" in d,
              "first item S: every label of the line is weak", out(r) or d.hex())

        r, d = assemble("         dc    i2'e1',s2'e2'\n")
        check(r.returncode == 0 and b"\xeb\x02\x83\x02e1\x00" in d and b"\xeb\x02\x83\x02e2\x00" in d,
              "first item I: the S item's label stays strong", out(r) or d.hex())

        r, d = assemble("here     dc    s2'here'\n")
        check(r.returncode == 0 and b"\xeb\x02\x87\x00\x00\x00\x00\x00" in d,
              "own-segment label stays a displacement ($87)", out(r) or d.hex())

        r, d = assemble("         dc    s1'5',s3'$123456'\n         dc    i1'$5A'\n")
        check(r.returncode == 0 and b"\x05\x56\x34\x12\x5a" in d,
              "constant soft references are plain bytes", out(r) or d.hex())

        r, d = assemble("         dc    s4'ext'\n", orca=False)
        check(r.returncode != 0 and "soft reference needs an ORCA/APW object" in (r.stdout + r.stderr),
              "non-ORCA output refuses a soft reference", "rc %d %s" % (r.returncode, out(r)))

        r, d = assemble("         dc    s2'ext'\n         dc    i2'ext'\n")
        check(r.returncode == 0 and b"\xeb\x02\x82\x03ext\x00" in d and b"\xeb\x02\x83\x03ext\x00" in d,
              "weak is per line, not per symbol", out(r) or d.hex())
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())