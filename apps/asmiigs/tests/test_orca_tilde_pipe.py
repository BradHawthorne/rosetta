#!/usr/bin/env python3
"""ORCA/APW: a pipe shift of a ~label is the shifted relocation.  Ledger ASM-239.

ORCA's PH4 and PUTS macros push a string's address as `PEA +(~L1-1)|-16` and
`PEA ~L1-1` (Apple IIGS samples TextSamples Hello and CLine).  The classifier
behind the pipe shift (expr_net_reloc_count) took the `~` of ~L1 as an
operator, so the operand was refused: "unsupported dependent ORCA pipe shift".
parse_unary has read `~` before a letter as a label since ASM-207.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile

BASE = 0x123400
SRC = ("T        START\n"
       "         PEA   +(~L1-1)|-16\n"
       "         PEA   ~L1-1\n"
       "         PEA   +(~AB)|-16\n"
       "         PEA   ~AB|-16\n"
       "~L1      RTL\n"
       "~AB      RTL\n"
       "         END\n")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        p = {k: os.path.join(tmp, k) for k in ("t.asm", "t.omf", "t.bin")}
        with open(p["t.asm"], "w", newline="\n") as f:
            f.write(SRC)
        r = run([a.asmiigs, "--dialect-orca", p["t.asm"], "-o", p["t.omf"]])
        check(r.returncode == 0, "assemble", (r.stdout + r.stderr)[:300])
        r = run([a.linkiigs, p["t.omf"], "--format", "binary", "--base", hex(BASE), "-o", p["t.bin"]])
        if r.returncode != 0:
            check(False, "link", (r.stdout + r.stderr)[:300])
        else:
            b = open(p["t.bin"], "rb").read()
            l1 = BASE + 12
            hi = ((l1 - 1) >> 16) & 0xFFFF
            check(b[0:3] == bytes([0xF4, hi & 0xFF, hi >> 8]), "PEA +(~L1-1)|-16 pushes the bank word", b[:9].hex(" "))
            lo = (l1 - 1) & 0xFFFF
            check(b[3:6] == bytes([0xF4, lo & 0xFF, lo >> 8]), "PEA ~L1-1 pushes the low word", b[:9].hex(" "))
            ab = BASE + 13
            check(b[6:9] == bytes([0xF4, (ab >> 16) & 0xFF, 0]), "PEA +(~AB)|-16 pushes the bank word", b[:12].hex(" "))
            check(b[9:12] == bytes([0xF4, (ab >> 16) & 0xFF, 0]), "PEA ~AB|-16 (PUTS) pushes the bank word", b[:12].hex(" "))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())