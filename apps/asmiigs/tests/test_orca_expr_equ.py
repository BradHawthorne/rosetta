#!/usr/bin/env python3
"""ORCA/APW: an EQU whose operand is no constant is an expression label.
Ledger ASM-235.

Asm65816 2.1.0 keeps such an EQU as an expression (LBFLAG LBEXPR: FPas1 skips
the value check, SLEXP lists the stored tokens into the postfix of every
operand that uses the name, SOPLS folds only constants and a same-segment
difference).  FAsmb.asm SCPCS: `LEN EQU ENDPROG-ASM41-2`, ENDPROG in another
file (Z.EndP); the shipped Asm65816 has `LDY #LEN` = A0 EE B8, the linker's
value.  asmiigs warned "undefined symbol ENDPROG (its value is taken as 0)" and
wrote -ASM41-2.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

BASE = 0x2000
EXT = "ENDPROG  START\n         RTL\n         END\n"   # linked last, as Z.EndP
MAIN = ("A41      START\n         RTL\n         END\n"
        "SC       START\n         LONGA ON\n         LONGI ON\n"
        "LEN      EQU   ENDPROG-A41-2\n"
        "LEN2     EQU   LEN+1\n"
        "FWD      EQU   LATER-SC\n"
        "         LDY   #LEN\n"
        "         LDA   A41+LEN-1\n"
        "         LDY   #LEN2\n"
        "         LDY   #FWD\n"
        "LATER    RTS\n"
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
        p = {k: os.path.join(tmp, k) for k in ("ext.asm", "ext.omf", "m.asm", "m.omf", "m.bin", "lone.bin")}
        for k, src in (("ext.asm", EXT), ("m.asm", MAIN)):
            with open(p[k], "w", newline="\n") as f:
                f.write(src)
        r = run([a.asmiigs, "--dialect-orca", p["ext.asm"], "-o", p["ext.omf"]])
        check(r.returncode == 0, "ext: assemble", (r.stdout + r.stderr)[:300])
        r = run([a.asmiigs, "--dialect-orca", p["m.asm"], "-o", p["m.omf"]])
        msg = r.stdout + r.stderr
        check(r.returncode == 0, "main: assemble", msg[:300])
        check("taken as 0" not in msg, "no 'value is taken as 0' for ENDPROG (an external)", msg[:300])
        r = run([a.linkiigs, p["m.omf"], p["ext.omf"], "--format", "binary", "--base", hex(BASE), "-o", p["m.bin"]])
        if r.returncode != 0:
            check(False, "link", (r.stdout + r.stderr)[:300])
        else:
            b = open(p["m.bin"], "rb").read()
            sc = b[1:]                                   # A41 is one RTL at BASE
            endprog = BASE + len(b) - 1                  # its one RTL ends the image
            v = (endprog - BASE - 2) & 0xFFFF
            check(sc[0:3] == bytes([0xA0, v & 0xFF, v >> 8]), "LDY #LEN is ENDPROG-A41-2 (%04X)" % v, sc[:16].hex(" "))
            e3 = endprog - 3
            check(sc[3:6] == bytes([0xAD, e3 & 0xFF, e3 >> 8]), "LDA A41+LEN-1 is ENDPROG-3", sc[:16].hex(" "))
            v2 = (v + 1) & 0xFFFF
            check(sc[6:9] == bytes([0xA0, v2 & 0xFF, v2 >> 8]), "LDY #LEN2 (LEN+1) carries LEN's expression", sc[:16].hex(" "))
            check(sc[9:12] == bytes([0xA0, 0x0C, 0x00]), "LDY #FWD: a later label of the segment is a constant", sc[:16].hex(" "))
        r = run([a.linkiigs, p["m.omf"], "--format", "binary", "--base", hex(BASE), "-o", p["lone.bin"]])
        check(r.returncode != 0 and "ENDPROG" in r.stdout + r.stderr,
              "without ENDPROG the link fails on ENDPROG (no silent 0)", (r.stdout + r.stderr)[:300])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())