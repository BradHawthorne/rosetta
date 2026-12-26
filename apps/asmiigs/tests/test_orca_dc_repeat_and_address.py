#!/usr/bin/env python3
"""ORCA/M DC repeat counts and the bare A type.  Ledger ASM-210.

Assembler Reference p. 320: "The operand begins with an optional repeat count,
which must be in the range 1 to 255 decimal" -- `dc 2i'2,3',i1'4'` is
02 00 03 00 02 00 03 00 04.  p. 322: `nA[x]'expression,...'`, "If x is
omitted, the A DC defaults to two-byte values."  asmiigs skipped any counted
item to the next comma and stored a bare A as characters, rc 0; an item it
cannot read is now a located error, not a silent drop.  Bytes are compared.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SUMMARY = "ORCA/M DC repeat counts and A type (bytes checked)"
M = "main     start\n"
CASES = [
    ("manual p. 320: dc 2i'2,3',i1'4'", M + "         dc 2i'2,3',i1'4'\n         end\n",
     "020003000200030004", 0),
    ("dc 3i1'7'", M + "         dc 3i1'7'\n         end\n", "070707", 0),
    ("dc 2h'AB' and 2c'xy'", M + "         dc 2h'AB',2c'xy'\n         end\n", "ABAB78797879", 0),
    ("bare A is a two-byte address list",
     M + "         dc a'x,y'\nx        dc i1'1'\ny        dc i1'2'\n         end\n", "040005000102", 0),
    ("dc 2a4'x'", M + "         dc 2a4'x'\nx        dc i1'1'\n         end\n", "080000000800000001", 0),
    ("repeat count 0 is an error", M + "         dc 0i1'1'\n         end\n", "repeat count must be 1 to 255", 1),
    ("an unreadable item is a located error, not dropped",
     M + "         dc i1'1',q'2'\n         end\n", "unsupported or malformed item", 1),
]

def run(asm: str, cases) -> int:
    fails = []
    for name, src, want, want_rc in cases:
        with tempfile.TemporaryDirectory(prefix="asmdc_") as td:
            path = os.path.join(td, "m.asm")
            with open(path, "w", newline="\n") as fh:
                fh.write(src)
            out = path + ".bin"
            r = subprocess.run([asm, "--format", "bin", path, "-o", out], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            got = open(out, "rb").read().hex().upper() if os.path.isfile(out) else None
            bad = []
            if want_rc == 0:
                if got != want:
                    bad.append("bytes %s, want %s" % (got, want))
                if r.returncode != 0:
                    bad.append("rc %d, want 0" % r.returncode)
                if "warning" in o.lower():
                    bad.append("unexpected warning")
            else:
                if r.returncode == 0:
                    bad.append("rc 0, want an error")
                if want not in o:
                    bad.append("diagnostic lacks %r" % want)
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-400:]))
            else:
                print("  PASS  " + name)
    for f in fails:
        print("FAIL: " + f)
    return 1 if fails else 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    rc = run(os.path.abspath(ap.parse_args().asmiigs), CASES)
    if rc == 0:
        print("PASS: " + SUMMARY)
    return rc


if __name__ == "__main__":
    sys.exit(main())