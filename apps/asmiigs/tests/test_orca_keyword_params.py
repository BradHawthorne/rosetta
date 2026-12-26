#!/usr/bin/env python3
"""ORCA keyword macro parameters: `name=value` sets the parameter so named.  Ledger ASM-238.

Asm65816 2.1.0 FMcro SMOPN EN8-EN15: an actual parameter with `=` before its
first comma or blank, outside quotes, is a keyword parameter; SSPFN finds the
parameter by name (error 22 if there is none) and the value is evaluated as a
positional one.  Every operand still advances the position count (EN16).
ORCA's PUTS/GETS/PUT2 calls use it (`puts #'Hello world.',cr=t` in Apple's
TextSamples Hello; `cr=t`, `errout=t` across the ORCA Shell and Linker).
asmiigs took `cr=t` as the next positional parameter: silently wrong code.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile

MAC = ("         MACRO\n"
       "&LAB     PUTX  &N1,&F1,&CR,&ERROUT\n"
       "&LAB     ANOP\n"
       "         AIF   C:&F1=0,.D\n"
       "         LDA   #&F1\n"
       ".D\n"
       "         LDX   #$1C0C+(C:&ERROUT*256)-(512*C:&CR)\n"
       "         LDY   #&N1\n"
       "         MEND\n"
       "         MACRO\n"
       "&LAB     STRX  &S\n"
       "&LAB     DC    C'&S'\n"
       "         MEND\n")
GOOD = MAC + ("T        START\n"
              "         PUTX  1,cr=t\n"            # F1 unset, CR set
              "         PUTX  2,errout=t,cr=t\n"   # both keywords
              "         PUTX  3,5\n"               # positional F1
              "         PUTX  F1=6,N1=4\n"         # keywords out of order
              "         STRX  'a=b'\n"             # quoted '=' is positional text
              "         END\n")
BAD = MAC + ("T        START\n"
             "         PUTX  1,crx=t\n"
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

    def ldx(c, e):
        v = (0x1C0C + e * 256 - 512 * c) & 0xFFFF
        return bytes([0xA2, v & 0xFF, v >> 8])

    with tempfile.TemporaryDirectory() as tmp:
        p = {k: os.path.join(tmp, k) for k in ("t.asm", "t.omf", "t.bin", "b.asm", "b.omf")}
        with open(p["t.asm"], "w", newline="\n") as f:
            f.write(GOOD)
        r = run([a.asmiigs, "--dialect-orca", p["t.asm"], "-o", p["t.omf"]])
        check(r.returncode == 0, "assemble", (r.stdout + r.stderr)[:300])
        r = run([a.linkiigs, p["t.omf"], "--format", "binary", "--base", "0x2000", "-o", p["t.bin"]])
        if r.returncode != 0:
            check(False, "link", (r.stdout + r.stderr)[:300])
        else:
            b = open(p["t.bin"], "rb").read()
            ldy = lambda v: bytes([0xA0, v & 0xFF, v >> 8])
            lda = lambda v: bytes([0xA9, v & 0xFF, v >> 8])
            want = (ldx(1, 0) + ldy(1) +
                    ldx(1, 1) + ldy(2) +
                    lda(5) + ldx(0, 0) + ldy(3) +
                    lda(6) + ldx(0, 0) + ldy(4))
            check(b[:len(want)] == want, "cr=t / errout=t / F1=6,N1=4 bind by name",
                  b[:len(want)].hex(" ") + " want " + want.hex(" "))
            check(b[len(want):len(want) + 3] == b"a=b", "quoted 'a=b' stays positional",
                  b[len(want):len(want) + 3].hex(" "))
        with open(p["b.asm"], "w", newline="\n") as f:
            f.write(BAD)
        r = run([a.asmiigs, "--dialect-orca", p["b.asm"], "-o", p["b.omf"]])
        out = r.stdout + r.stderr
        check(r.returncode != 0 and "error 22" in out, "unknown keyword is ORCA error 22", out[:300])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())