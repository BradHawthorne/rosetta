#!/usr/bin/env python3
"""A RECORD field does not shadow a real equate of the same bare name.  Ledger ASM-141.

A.U.G/Finder/icons2.aii, inside PROC openIcon:

    FinderInfo  RECORD  0
    location    DS.W    2
    windRect    DS.W    4
    windView    DS.W    1           ; offset 12
                ENDR

and windowBlk.equ has `windView equ windID+2` (6).  Every bare `ldy #windView`
after the record in openIcon is `A0 06 00` in Apple's FINDER: a field is
reached as FinderInfo.windView.  asmiigs gave each bare field name a per-PROC
key, consulted before the bare name, so the rest of openIcon read 12 (8 sites).

Checks (listing bytes):
  - file `windView equ 6`; a PROC with the record, then `ldy #windView`: A0 06 00;
  - the qualified `ldy #FinderInfo.windView` is still A0 0C 00;
  - with no equate of the name, a bare field reference inside the PROC is still
    the field's offset (A0 0C 00), and two PROCs whose records reuse a field name
    each read their own (A0 02 00, A0 04 00).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

HEAD = "\tMACHINE\tM65816\n\tLONGI\tON\n"
REC = ("FinderInfo\tRECORD\t0\nlocation\tDS.W\t2\nwindRect\tDS.W\t4\nwindView\tDS.W\t1\n\tENDR\n")
SHADOW = HEAD + "windView\tequ\t6\n" + ("P\tPROC\n" + REC + "\tldy #windView\n\tldy #FinderInfo.windView\n"
                                         "\trtl\n\tENDP\n\tEND\n")
NOEQU = HEAD + ("P\tPROC\n" + REC + "\tldy #windView\n\trtl\n\tENDP\n"
                "Q\tPROC\nR1\tRECORD\t0\na\tDS.W\t1\npb\tDS.W\t1\n\tENDR\n\tldy #pb\n\trtl\n\tENDP\n"
                "S\tPROC\nR2\tRECORD\t0\na2\tDS.L\t1\npb\tDS.W\t1\n\tENDR\n\tldy #pb\n\trtl\n\tENDP\n\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-recsh-") as tmp:
        def ldys(name, src):
            p = os.path.join(tmp, name + ".aii")
            open(p, "w", encoding="ascii", newline="\n").write(src)
            l = os.path.join(tmp, name + ".lst")
            r = subprocess.run([a.asmiigs, p, "-o", os.path.join(tmp, name + ".omf"), "-l", l],
                               capture_output=True, text=True)
            t = open(l, encoding="utf-8", errors="replace").read() if os.path.isfile(l) else ""
            return r, [m.upper() for m in re.findall(r"\bA0 ([0-9A-Fa-f]{2}) 00\s+ldy", t)]

        r, got = ldys("shadow", SHADOW)
        check("bare windView after the record is the equate (06); FinderInfo.windView is the field (0C)",
              r.returncode == 0 and got == ["06", "0C"], f"{got} {(r.stdout + r.stderr).strip()[-160:]}")
        r, got = ldys("noequ", NOEQU)
        check("no equate: bare field is its offset (0C); reused `pb` per PROC (02, 04)",
              r.returncode == 0 and got == ["0C", "02", "04"], f"{got} {(r.stdout + r.stderr).strip()[-160:]}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
