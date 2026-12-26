#!/usr/bin/env python3
"""A macro's `IF name THEN` reads the symbol's value.  Ledger ASM-147.

GS.OS/FSTs/AppleShare/Src/Equates.aii:

    DebugCode   equ 0
            macro
    &lab    ProcName &name
            IF DebugCode THEN
    &lab    brl over&sysndx
            dc.w $7771              ; unique value for NiftyList
            dc.b &len(&name),'&name'
    over&sysndx
            ENDIF
            mend

The macro preprocessor read `DebugCode` as a non-empty string, which is true, so
every routine carried a `brl` and a NiftyList name.  Apple's APPLESHARE.FST has
none (its header's app_entry starts `4B AB`, where ours had `82 0C 00 71 77 09
"app_entry"`).

Checks (dc.w words of one PROC, through linkiigs --format binary):
  - IF Zero (equ 0) is false; IF One (equ 1) is true;
  - IF &flag on a macro string variable keeps its string truthiness;
  - IF Nowhere (an undefined name) keeps the old reading (true);
  - IF 'Zero' (quoted) is a string, so true.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

T = "\t"


def arm(cond: str, val: int) -> list[str]:
    return [T + T + "IF " + cond + " THEN", T + T + "dc.w" + T + str(val), T + T + "ENDIF"]


SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "Zero" + T + T + "equ" + T + "0",
    "One" + T + T + "equ" + T + "1",
    T + T + "macro", "&lab" + T + T + "M" + T + "&flag",
    *arm("Zero", 0x0BAD), *arm("One", 1), *arm("&flag", 2), *arm("Nowhere", 3), *arm("'Zero'", 4),
    T + T + "dc.w" + T + "5",
    T + T + "mend",
    "X" + T + T + "PROC", T + T + "M" + T + "yes", T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-mif-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.omf"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        subprocess.run([a.linkiigs, "a.omf", "--format", "binary", "-o", "a.bin"], cwd=tmp, capture_output=True)
        p = os.path.join(tmp, "a.bin")
        img = open(p, "rb").read() if os.path.isfile(p) else b""
        w = [int.from_bytes(img[i:i + 2], "little") for i in range(0, len(img) - 1, 2)]
        check("IF Zero (equ 0) is false: no $0BAD", 0x0BAD not in w, str(w))
        check("IF One (equ 1) is true", 1 in w, str(w))
        check("IF &flag ('yes') keeps string truthiness", 2 in w, str(w))
        check("IF Nowhere (undefined) keeps the old reading", 3 in w, str(w))
        check("IF 'Zero' (quoted) is a string, true", 4 in w, str(w))
        check("image is exactly 1,2,3,4,5", w == [1, 2, 3, 4, 5], str(w))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
