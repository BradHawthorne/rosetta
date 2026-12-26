#!/usr/bin/env python3
"""ORCA/APW: open code has symbolic parameters.  Ledger ASM-237.

Asm65816 2.1.0 FORML expands the symbolic parameters of every source line,
open code included, and open code may declare and set them (GBLx/LCLx/SETx
are not macro-only in the Asm.asm DOP table).  &SYSDATE is 'DD MMM YY' and
&SYSTIME 'HH:MM' (FAsmb STIME).  Apple's HodgePodge Dialog.asm has
`dc c'&SysDate'` in open code; the shipped load file holds '05 Nov 91'.
asmiigs --dialect-orca wrote the literal text &SysDate, and `DC C'&X'` after
`&X SETC 'ab'` wrote &X.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile

BASE = 0x2000
SRC = ("         GBLC  &X\n"
       "&X       SETC  'ab'\n"
       "         GBLA  &N\n"
       "&N       SETA  3+4\n"
       "&L       SETC  'HERE'\n"
       "T        START\n"
       "         DC    C'&X'\n"
       "         DC    I1'&N'\n"
       "         DC    C'&SysDate'\n"
       "         DC    C'&SysTime'\n"
       "&L       BRA   HERE\n"
       "         RTS\n"
       "         END\n")
BAD = ("T        START\n"
       "         DC    C'&Nope'\n"
       "         END\n")


def run(cmd, env=None):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60, env=env)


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

    env = dict(os.environ, SOURCE_DATE_EPOCH="689299200")   # 1991-11-05 00:00 UTC
    with tempfile.TemporaryDirectory() as tmp:
        p = {k: os.path.join(tmp, k) for k in ("t.asm", "t.omf", "t.bin", "b.asm", "b.omf")}
        for k, src in (("t.asm", SRC), ("b.asm", BAD)):
            with open(p[k], "w", newline="\n") as f:
                f.write(src)
        r = run([a.asmiigs, "--dialect-orca", p["t.asm"], "-o", p["t.omf"]], env)
        check(r.returncode == 0, "assemble", (r.stdout + r.stderr)[:300])
        r = run([a.linkiigs, p["t.omf"], "--format", "binary", "--base", hex(BASE), "-o", p["t.bin"]])
        if r.returncode != 0:
            check(False, "link", (r.stdout + r.stderr)[:300])
        else:
            b = open(p["t.bin"], "rb").read()
            check(b[0:2] == b"ab", "DC C'&X' after open-code &X SETC 'ab' is 'ab'", b[:20].hex(" "))
            check(b[2:3] == b"\x07", "DC I1'&N' after &N SETA 3+4 is 7", b[:20].hex(" "))
            check(b[3:12] == b"05 Nov 91", "&SysDate is ORCA's DD MMM YY", repr(b[3:12]))
            check(b[12:17] == b"00:00", "&SysTime is ORCA's HH:MM", repr(b[12:17]))
            check(b[17:20] == bytes([0x80, 0xFE, 0x60]), "label field &L is HERE: BRA HERE branches to itself",
                  b[17:20].hex(" "))
        r = run([a.asmiigs, "--dialect-orca", p["b.asm"], "-o", p["b.omf"]], env)
        msg = r.stdout + r.stderr
        check(r.returncode != 0 and "Undefined Symbolic Parameter" in msg and "Nope" in msg,
              "an undefined parameter in open code is ORCA error 22, not text", msg[:300])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())