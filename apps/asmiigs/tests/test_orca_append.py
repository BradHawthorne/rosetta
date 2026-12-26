#!/usr/bin/env python3
"""ORCA/M APPEND.  Ledger ASM-200.

ORCA/M 2.0 p. 319: "Processing is transferred to the beginning of the file
pathname.  Any lines following the APPEND directive in the original file are
ignored."  APW has the same directive (CPW 5-14); MPW 3.0 has none.  asmiigs
called APPEND an unknown instruction, so ORCA's own Asm.asm (Asm65816 2.1.0,
line 1339) could not be assembled.

Dialect: an ORCA file here has START/END, an MPW file PROC/ENDP.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# (name, main file, {other files}, expected flat-binary bytes or None = must fail, must-match)
CASES = [
    ("ORCA: APPEND continues in the appended file; lines after it are ignored",
     "a.asm", "main     start\n         longa off\n         lda   #1\n         append a2.asm\n"
              "         brk\n         end\n",
     {"a2.asm": "         lda   #2\n         rtl\n         end\n"}, "A901A9026B", None),
    ("ORCA: APPEND inside a COPY file returns to the line after the COPY",
     "b.asm", "main     start\n         longa off\n         copy  b2.asm\n         rtl\n         end\n",
     {"b2.asm": "         lda   #3\n         append b3.asm\n         brk\n",
      "b3.asm": "         lda   #4\n"}, "A903A9046B", None),
    ("ORCA: a missing APPEND file is an error",
     "c.asm", "main     start\n         append nosuch.asm\n         rtl\n         end\n",
     {}, None, r"APPEND: file could not be opened: nosuch\.asm"),
    ("MPW: APPEND is not a directive",
     "d.aii", "main     proc\n         append d2.aii\n         rtl\n         endp\n         end\n",
     {"d2.aii": "         rtl\n"}, None, r"APPEND is not an MPW IIGS directive"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    fails = []
    for name, fn, src, others, want, must in CASES:
        with tempfile.TemporaryDirectory(prefix="asm200_") as td:
            for f, text in [(fn, src)] + list(others.items()):
                with open(os.path.join(td, f), "w", newline="\n") as fh:
                    fh.write(text)
            s = os.path.join(td, fn)
            out = s + ".bin"
            r = subprocess.run([asm, "--format", "bin", s, "-o", out], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            bad = []
            if want is None:
                if r.returncode == 0:
                    bad.append("rc 0, want failure")
            else:
                got = open(out, "rb").read().hex().upper() if os.path.isfile(out) else None
                if r.returncode != 0:
                    bad.append("rc %d, want 0" % r.returncode)
                if got != want:
                    bad.append("bytes %s, want %s" % (got, want))
            if must and not re.search(must, o):
                bad.append("missing /%s/" % must)
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-400:]))
            else:
                print("  PASS  " + name)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: APPEND follows ORCA/M p. 319; MPW has none")
    return 0


if __name__ == "__main__":
    sys.exit(main())