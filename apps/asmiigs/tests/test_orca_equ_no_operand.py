#!/usr/bin/env python3
"""ORCA/APW: `X EQU` with no operand is 'Missing Operand'.  Ledger ASM-240.

Asm65816 2.1.0 FSntx PIMDR evaluates an EQU/GEQU operand with SOPND, whose
IN2 is `ERROR #6 operand not found` when SOPRF finds no operand; FAsmb LERRT
gives #6 level 16.  asmiigs defined X as 0 with no message.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile

CASES = {
    "equ": ("T        START\n         LDA   #X\n         RTS\nX        EQU\n         END\n", False),
    "gequ": ("X        GEQU\nT        START\n         LDA   #X\n         RTS\n         END\n", False),
    "blank": ("T        START\n         LDA   #X\n         RTS\nX        EQU   \n         END\n", False),
    "ok": ("T        START\n         LDA   #X\n         RTS\nX        EQU   5\n         END\n", True),
}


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
        for name, (src, good) in CASES.items():
            s, o = os.path.join(tmp, name + ".asm"), os.path.join(tmp, name + ".omf")
            with open(s, "w", newline="\n") as f:
                f.write(src)
            r = run([a.asmiigs, "--dialect-orca", s, "-o", o])
            out = r.stdout + r.stderr
            if good:
                check(r.returncode == 0, "X EQU 5 assembles", out[:300])
            else:
                check(r.returncode != 0 and "Missing Operand" in out,
                      "%s with no operand is ORCA error 6" % name, out[:300])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())