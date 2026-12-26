#!/usr/bin/env python3
"""ORCA `dc r'label[,label...]'` hard references.  Ledger ASM-228.

ORCA/M 2.0 p. 322: R "generates a reference to an address in the object module
without saving the address in the final program ... this directive does not take up
space".  Asm65816 2.1.0 FSntx SDCHD reads label names only (SLABL) and FKeep SKHRD
writes each as a $E5 hard reference ($E5 + name) where the line sits.  The shipped
ORCA/M 2.0 SysLib carries them (~STARTDESK: STRONG ~ENDDESK, from nl.asm
`dc r'~EndDesk'`).  asmiigs read R as I and wrote a 2-byte address into the code.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile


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
        n = [0]

        def assemble(body, orca=True, seg="main     start\n"):
            n[0] += 1
            src, obj = os.path.join(tmp, "t%d.asm" % n[0]), os.path.join(tmp, "t%d.omf" % n[0])
            with open(src, "w", newline="\n") as f:
                f.write(seg + body + "         end\n")
            r = run([a.asmiigs] + (["--dialect-orca"] if orca else []) + [src, "-o", obj])
            d = open(obj, "rb").read() if r.returncode == 0 and os.path.exists(obj) else b""
            return r, d

        def out(r):
            return (r.stdout + r.stderr).strip()[:200]

        r, d = assemble("         lda   #1\n         dc    r'~EndDesk'\n         rtl\n")
        check(r.returncode == 0 and b"\xe5\x08~EndDesk" in d,
              "dc r writes $E5 + name", out(r) or d.hex())
        check(b"\x83\x08~EndDesk" not in d and b"\xa9\x01\x00\x6b" not in d
              and b"\x03\xa9\x01\x00\xe5\x08~EndDesk\x01\x6b\x00" in d,
              "no bytes: the record sits between lda and rtl", d.hex())
        check(d[8:12] == b"\x04\x00\x00\x00", "segment length 4 (lda #1, rtl)", d[:16].hex())

        r, d = assemble("         dc    r'fputc,fgetc'\n         rtl\n")
        i, j = d.find(b"\xe5\x05fputc"), d.find(b"\xe5\x05fgetc")
        check(r.returncode == 0 and 0 <= i < j, "two names, two records, in order", out(r) or d.hex())

        r, d = assemble("kk       dc    r'x'\n         dc    i2'1'\n", seg="~d       data\n")
        check(r.returncode == 0 and b"\xef\x02kk\x00\x00K\x00\xe5\x01x" in d,
              "label on the line: LOCAL len 0 type K, then the reference", out(r) or d.hex())

        r, d = assemble("         dc    r'5'\n")
        check(r.returncode != 0 and "DC R: operand syntax" in out(r),
              "a number is not a label (SLABL)", "rc %d %s" % (r.returncode, out(r)))
        r, d = assemble("         dc    r'a+1'\n")
        check(r.returncode != 0 and "DC R: operand syntax" in out(r),
              "an expression is not a label", "rc %d %s" % (r.returncode, out(r)))

        r, d = assemble("         dc    r'lib'\n         rtl\n", orca=False)
        check(r.returncode != 0 and "hard reference needs an ORCA/APW object" in out(r),
              "non-ORCA output refuses a hard reference", "rc %d %s" % (r.returncode, out(r)))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())