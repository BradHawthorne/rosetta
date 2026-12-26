#!/usr/bin/env python3
"""An EQU constant inside a RECORD is not offset by a typed import.  Ledger ASM-151.

GS.OS/FSTs/AppleShare/Src/Equates.aii, RECORD tdata, holds flag constants among
its storage fields:

    fSetRights  equ 1
    fSetMask    equ 7               ; all flags set

and the routines say `import mydata:tdata` / `with dp,mydata` / `and #fSetMask`.
The typed import made every tdata member an offset from mydata (ASM-70), the
constants too, so the `and` relocated to mydata+7.  Apple's APPLESHARE.FST has
`and #$0007`.

Checks (one PROC; its object's listing and expressions):
  - `and #K` under `with mydata` is `29 07 00` and carries no expression;
  - `lda fld` (a ds field) under the same WITH still relocates to mydata;
  - `lda #L` where `L equ *` inside the record is a field-like offset: still
    relocated (operand depends on the record's location);
  - `lda #A2` where `A2 equ fld` (another member) is located too.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

T = "\t"
SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "tdata" + T + T + "record" + T + "0",
    "f0" + T + T + "ds.w" + T + "1",
    "fld" + T + T + "ds.w" + T + "1",
    "K" + T + T + "equ" + T + "7" + T + T + "; a constant",
    "L" + T + T + "equ" + T + "*",
    "A2" + T + T + "equ" + T + "fld",
    "g" + T + T + "ds.w" + T + "1",
    T + T + "endr",
    "P" + T + T + "PROC",
    T + T + "import" + T + "mydata:tdata",
    T + T + "with" + T + "mydata",
    T + T + "and" + T + "#K",
    T + T + "lda" + T + "fld",
    T + T + "lda" + T + "#L",
    T + T + "lda" + T + "#A2",
    T + T + "endwith",
    T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-reccon-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.o", "-l", "a.lst"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        lst = open(os.path.join(tmp, "a.lst"), encoding="latin-1").read() \
            if os.path.isfile(os.path.join(tmp, "a.lst")) else ""
        ops = re.findall(r"^\s*\d+\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)\s*\t\t(and|lda)\t(\S+)", lst, re.M)
        got = [(m, o, b.strip()) for _addr, b, m, o in ops]
        print("   ", got)
        d = subprocess.run([a.dumpiigs, os.path.join(tmp, "a.o")], capture_output=True, text=True)
        labels = re.findall(r"PushLabel\s+\(\$83\)\s+label=(\S+)", d.stdout)
        check("and #K is 29 07 00", got[:1] == [("and", "#K", "29 07 00")], str(got[:1]))
        check("lda fld is absolute AD 02 00", got[1:2] == [("lda", "fld", "AD 02 00")], str(got[1:2]))
        check("three operands name mydata (fld, L, A2), and K none", labels == ["mydata"] * 3, str(labels))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
