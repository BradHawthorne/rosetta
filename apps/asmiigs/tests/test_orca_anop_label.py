#!/usr/bin/env python3
"""ORCA/APW: a long label on a macro call reaches its `&LAB ANOP`.
Ledger ASM-236.

asmiigs turns a macro body's `&LAB ANOP` into a synthesized `<label> EQU *`
line.  It was written with TABs, and under the ORCA column rule (ASM-215,
ORCA SysTabs stops at columns 10, 16 and 41) a label of nine or more
characters pushed the `*` to column 41 after two blanks: the `*` became the
comment, the EQU had no operand, and the label was 0 with no diagnostic.
Apple's HodgePodge (1659 samples, Window.asm DoCloseItem) has
`bne ThereIsOne` / `ThereIsOne ph4 WhichWindow`: the shipped load file has
D0 01, asmiigs wrote D0 E6 (a branch to the segment's start).  Asm65816 2.1.0
handles ANOP itself and gives the label the location counter.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile

BASE = 0x2000
SRC = ("         MACRO\n"
       "&LAB     PH4   &N\n"
       "&LAB     ANOP\n"
       "         LDA   &N+2\n"
       "         PHA\n"
       "         LDA   &N\n"
       "         PHA\n"
       "         MEND\n"
       "T        START\n"
       "         LONGA ON\n"
       "         LONGI ON\n"
       "         BNE   ThereIsOne\n"
       "GotIt    RTS\n"
       "ThereIsOne PH4 W\n"
       "         BCC   GotIt\n"
       "         BNE   Abcdefghijklmnopqrst\n"
       "Abcdefghijklmnopqrst PH4 W\n"
       "Short    PH4   W\n"
       "         BRA   Short\n"
       "         RTS\n"
       "W        DS    4\n"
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
            check(b[0:2] == bytes([0xD0, 0x01]), "BNE ThereIsOne (10 chars, macro line) is D0 01 as shipped HodgePodge",
                  b[:16].hex(" "))
            check(b[13:15] == bytes([0xD0, 0x00]), "BNE to a 20-char label on a macro line is D0 00", b[:20].hex(" "))
            check(b[11:13] == bytes([0x90, 0xF5]), "BCC GotIt (backward, short label) is 90 F5", b[:16].hex(" "))
            check(b[31:33] == bytes([0x80, 0xF6]), "BRA Short (8-char-or-less label on a macro line) is 80 F6",
                  b[24:36].hex(" "))
            w = BASE + 34
            check(b[3:6] == bytes([0xAD, (w + 2) & 0xFF, (w + 2) >> 8]), "PH4 W expands after the label", b[:8].hex(" "))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())