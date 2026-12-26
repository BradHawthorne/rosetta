#!/usr/bin/env python3
"""&I2S with a negative width fills with zeros.  Ledger ASM-142.

GS.OS/OS/GQuit/GQuit.Macros.src:718 builds START.GS.OS's version string:

    &verString  setc  &concat(&i2s(&major),'.',&i2s(&minor,-2))

with sys_version $0402.  Apple's shipped START.GS.OS has "4.02"; asmiigs
left-justified the minor number in spaces ("2 "), as ASM-28 read a negative
width.  A negative width is a minimum digit count filled with leading zeros;
a positive one right-justifies in spaces (ASM-28's `&TRIM(&I2S(x,6,1))`).

Checks (bytes of `dc.b '&s'` for each &s):
  - &I2S(4) . &I2S(2,-2)  -> "4.02";
  - &I2S($AB,-4,1)        -> "00AB";
  - &I2S(123,-2)          -> "123" (wider than the width);
  - &I2S(2,3)             -> "  2" (positive width, unchanged).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

T = "\t"
CASES = [("&concat(&i2s(4),'.',&i2s(2,-2))", b"4.02"), ("&i2s($AB,-4,1)", b"00AB"),
         ("&i2s(123,-2)", b"123"), ("&i2s(2,3)", b"  2")]
SRC = "\n".join(
    [T + T + "MACHINE" + T + "M65816",
     T + T + "MACRO", T + T + "EMIT", T + T + "LCLC" + T + "&s"] +
    sum([["&s" + T + T + "SETC" + T + expr, T + T + "DC.B" + T + "'&s'", T + T + "DC.B" + T + "0"]
         for expr, _ in CASES], []) +
    [T + T + "ENDM", "X" + T + T + "PROC", T + T + "EMIT", T + T + "ENDP", T + T + "END", ""])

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
    with tempfile.TemporaryDirectory(prefix="asm-i2s-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.omf"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        r = subprocess.run([a.linkiigs, "a.omf", "--format", "binary", "-o", "a.bin"], cwd=tmp,
                           capture_output=True, text=True)
        p = os.path.join(tmp, "a.bin")
        got = open(p, "rb").read().split(b"\x00") if os.path.isfile(p) else []
        for i, (expr, want) in enumerate(CASES):
            g = got[i] if i < len(got) else None
            check(f"{expr} -> {want.decode()!r}", g == want, f"got {g!r}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
