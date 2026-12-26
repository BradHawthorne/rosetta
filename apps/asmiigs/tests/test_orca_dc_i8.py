#!/usr/bin/env python3
"""ORCA `dc i5'...'` .. `dc i8'...'` as Asm65816 reads them.  Ledger ASM-224.

Asm65816 2.1.0 FSntx SDCIX sends sizes 5-8 to SDCI8: each value is decimal digits
with an optional sign (no expression, no `$`), blanks between characters are
skipped, the value must fit the field as a signed number ("Numeric Error in
Operand" otherwise), a minus sign negates, and the bytes are stored low first.
asmiigs refused every I5..I8 ("max I4"); SysLib uses I8.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

GOOD = [
    ("i8'1'", bytes([1] + [0] * 7)),
    ("i8'-1'", b"\xff" * 8),
    ("i5'1 2,-3'", bytes([12, 0, 0, 0, 0]) + bytes([0xFD] + [0xFF] * 4)),
    ("i6'140737488355327'", b"\xff" * 5 + b"\x7f"),
    ("i8'9223372036854775807'", b"\xff" * 7 + b"\x7f"),
    ("2i7'5'", (bytes([5] + [0] * 6)) * 2),
    ("i8'+300'", bytes([0x2C, 1] + [0] * 6)),
]
BAD = [
    ("i8'$10'", "operand syntax"),
    ("i8'lab'", "operand syntax"),
    ("i5'549755813888'", "Numeric Error"),
    ("i5'-549755813888'", "Numeric Error"),
    ("i8'9223372036854775808'", "Numeric Error"),
    ("i8'99999999999999999999'", "Numeric Error"),
    ("i8'1;'", "operand syntax"),
]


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
        def assemble(item, i):
            src, obj = os.path.join(tmp, "t%d.asm" % i), os.path.join(tmp, "t%d.omf" % i)
            with open(src, "w", newline="\n") as f:
                f.write("main     start\n         dc    i1'$A5'\n         dc    %s\n"
                        "         dc    i1'$5A'\n         end\n" % item)
            r = run([a.asmiigs, "--dialect-orca", src, "-o", obj])
            return r, (open(obj, "rb").read() if r.returncode == 0 and os.path.exists(obj) else b"")

        for i, (item, want) in enumerate(GOOD):
            r, d = assemble(item, i)
            check(r.returncode == 0 and (b"\xa5" + want + b"\x5a") in d, "dc %s" % item,
                  (r.stdout + r.stderr).strip()[:200])
        for i, (item, msg) in enumerate(BAD, 100):
            r, d = assemble(item, i)
            check(r.returncode != 0 and msg in (r.stdout + r.stderr), "dc %s is an error (%s)" % (item, msg),
                  "rc %d %s" % (r.returncode, (r.stdout + r.stderr).strip()[:200]))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
