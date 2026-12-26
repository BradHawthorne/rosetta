#!/usr/bin/env python3
"""A located error prints once and counts once.  Ledger ASM-201.

asmiigs walks the source several times (pass 1, the ASM-43 settle walks, the
final pass).  Every walk used to print the same located error again, so one
bad line printed three times and the summary said "2 error(s)".  A line reached twice in one
walk (a macro used twice, a file included twice) is two errors and stays so.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# (name, main file, {other files}, error-line regex, expected printed, expected count)
CASES = [
    ("MPW: one bad line prints once, 1 error",
     "a.aii", "         org $1000\n  ! bad line\n         rts\n", {},
     r"a\.aii:2:3: error: Expected mnemonic or directive", 1, 1),
    ("MPW: a macro used twice reports its bad line twice",
     "b.aii", "bad      macro\n         foobar\n         endm\n         org $1000\n"
              "         bad\n         bad\n         rts\n", {},
     r"(?i)b\.aii:\d+: error: Unknown instruction or macro: FOOBAR", 2, 2),
    ("MPW: a file included twice reports its bad line twice",
     "c.aii", "         org $1000\n         include 'c2.aii'\n         include 'c2.aii'\n         rts\n",
     {"c2.aii": "  ! bad in include\n"},
     r"c2\.aii:1:3: error: Expected mnemonic or directive", 2, 2),
    ("ORCA: one unknown op code prints once, 1 error",
     "d.asm", "main     start\n         frobnicate\n         rtl\n         end\n", {},
     r"d\.asm:2\S*: error: ", 1, 1),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    fails = []
    for name, fn, src, others, pat, nprint, ncount in CASES:
        with tempfile.TemporaryDirectory(prefix="asm201_") as td:
            for f, text in [(fn, src)] + list(others.items()):
                with open(os.path.join(td, f), "w", newline="\n") as fh:
                    fh.write(text)
            s = os.path.join(td, fn)
            r = subprocess.run([asm, "--format", "bin", s, "-o", s + ".bin"], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            bad = []
            if r.returncode == 0:
                bad.append("rc 0, want failure")
            got = len(re.findall(pat, o))
            if got != nprint:
                bad.append("printed %d times, want %d" % (got, nprint))
            m = re.search(r"(\d+) error\(s\)", o)
            if not m or int(m.group(1)) != ncount:
                bad.append("summary %s, want %d error(s)" % (m.group(0) if m else None, ncount))
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-600:]))
            else:
                print("  PASS  " + name)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: each located error prints once and counts once")
    return 0


if __name__ == "__main__":
    sys.exit(main())
