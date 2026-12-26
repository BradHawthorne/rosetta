#!/usr/bin/env python3
"""A numeric literal wider than 32 bits is reported, not silently truncated.

Ledger Appendix B ASM-33: `$1_2345_6789` assembled as `$23456789` with rc 0 and no
diagnostic.  The literal parser accumulates into 32 bits and shifted the excess
away in every radix.

The repair routes the condition through the existing ASM-30 path, so each site
gets the same LOCATED overflow warning as wrapping arithmetic.  As with ASM-30,
the bytes don't move: the value emitted is still the low 32 bits, so no golden
changes.  Literals of exactly 32 bits stay silent, asserted alongside, so the
warning can't be satisfied by firing on every large number.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """         MACHINE 65816
         ORG $2000
         DC I4'$123456789'
         DC I4'4294967296'
         DC I4'%1_0000_0000_0000_0000_0000_0000_0000_0000'
         DC I4'@40000000000'
         DC I4'$FFFFFFFF'
         DC I4'4294967295'
         DC I4'$0_FFFF_FFFF'
"""

# line -> the low 32 bits the source must still produce
WIDE = {3: 0x23456789, 4: 0x00000000, 5: 0x00000000, 6: 0x00000000}
QUIET = {7: 0xFFFFFFFF, 8: 0xFFFFFFFF, 9: 0xFFFFFFFF}


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, "w.s")
        out = os.path.join(d, "w.bin")
        with open(src, "w", newline="\n") as f:
            f.write(SRC)
        r = subprocess.run([ASM, "--format", "bin", "-o", out, src],
                           capture_output=True, text=True)
        text = r.stderr + r.stdout
        if r.returncode != 0 or not os.path.exists(out):
            print(f"FAIL: assembly rc={r.returncode}\n{text}")
            return 1
        data = open(out, "rb").read()
        warned = {int(m) for m in re.findall(r"line (\d+)\D[^\n]*overflow", text, re.I)}
        lines = sorted(list(WIDE) + list(QUIET))
        for i, line in enumerate(lines):
            got = int.from_bytes(data[4 * i:4 * i + 4], "little")
            want = WIDE.get(line, QUIET.get(line))
            if got != want:
                failures.append(f"line {line}: bytes ${got:08X}, want ${want:08X}")
            if line in WIDE and line not in warned:
                failures.append(f"line {line}: wider-than-32-bit literal not reported")
            if line in QUIET and line in warned:
                failures.append(f"line {line}: 32-bit literal reported as overflow")
    for f in failures:
        print("FAIL:", f)
    if failures:
        return 1
    print(f"ALL PASS: {len(WIDE)} wide literals reported, {len(QUIET)} 32-bit literals quiet, bytes stable")
    return 0


if __name__ == "__main__":
    sys.exit(main())
