#!/usr/bin/env python3
"""A LOAD never writes the file it names.  Ledger ASM-242.

asmiigs maps MPW's `LOAD 'Include.Symbols'` to a re-assembly of the source that
made the dump (ASM-149; with no Include.aii beside it, the sibling GenerateDump).
Apple's GenerateDump (GS/OS 6.0.1, GSToolbox/TextEdit) is `DUMP 'Include.Symbols'`,
so assembling GlobalIncludes with the source folder as the working directory
wrote a six-byte stand-in over TextEdit's 152,576-byte MPW symbol file.

Checks, in a temporary folder that is the working directory:
  - a sentinel Include.Symbols is byte-identical after `LOAD 'Include.Symbols'`
    re-assembles GenerateDump (which holds `DUMP 'Include.Symbols'`);
  - the symbols GenerateDump defines still reach the loading file (dc.w answer
    assembles to $002A);
  - the same for `LOAD 'x.dump'` mapped to x.aii, which holds `DUMP 'x.dump'`;
  - a DUMP in the main source still writes its file (the directive is unchanged
    outside a LOAD).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

T = "\t"
SENTINEL = b"MPW symbol dump stand-in: must survive\x00\x01\x02" * 8
failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def lines(*rows: str) -> str:
    return "\n".join(rows) + "\n"


def run(asm: str, tmp: str, src: str, out: str):
    return subprocess.run([asm, src, "-o", out], cwd=tmp, capture_output=True, text=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-loadnowrite-") as tmp:
        w = lambda n, s: open(os.path.join(tmp, n), "w", encoding="ascii", newline="\n").write(s)  # noqa: E731
        w("GenerateDump", lines(T + T + "MACHINE" + T + "M65816", "answer" + T + T + "equ" + T + "42",
                               T + T + "DUMP" + T + "'Include.Symbols'", T + T + "END"))
        w("x.aii", lines(T + T + "MACHINE" + T + "M65816", "other" + T + T + "equ" + T + "7",
                         T + T + "dump" + T + "'x.dump'", T + T + "END"))
        w("g.aii", lines(T + T + "LOAD" + T + "'Include.Symbols'", T + T + "load" + T + "'x.dump'",
                         "P" + T + T + "PROC" + T + "EXPORT", T + T + "dc.w" + T + "answer", T + T + "dc.w" + T + "other",
                         T + T + "ENDP", T + T + "END"))
        w("m.aii", lines(T + T + "MACHINE" + T + "M65816", "P" + T + T + "PROC" + T + "EXPORT", T + T + "rts",
                         T + T + "ENDP", T + T + "DUMP" + T + "'main.dump'", T + T + "END"))
        for name in ("Include.Symbols", "x.dump"):
            open(os.path.join(tmp, name), "wb").write(SENTINEL)
        r = run(a.asmiigs, tmp, "g.aii", "g.o")
        check("g.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-300:])
        for name in ("Include.Symbols", "x.dump"):
            b = open(os.path.join(tmp, name), "rb").read()
            check(f"{name} is unchanged after the LOAD that names it", b == SENTINEL, f"{len(b)} bytes")
        obj = open(os.path.join(tmp, "g.o"), "rb").read() if os.path.isfile(os.path.join(tmp, "g.o")) else b""
        check("the loaded symbols reach the loading file (2A 00 07 00 in the object)", b"\x2a\x00\x07\x00" in obj)
        r = run(a.asmiigs, tmp, "m.aii", "m.o")
        check("m.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-300:])
        check("a DUMP outside a LOAD still writes its file", os.path.isfile(os.path.join(tmp, "main.dump")))
    if failures:
        print(f"FAIL: load_no_write - {len(failures)} check(s): {failures}")
        return 1
    print("PASS: load_no_write")
    return 0


if __name__ == "__main__":
    sys.exit(main())