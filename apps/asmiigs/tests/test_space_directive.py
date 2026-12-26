#!/usr/bin/env python3
"""Ledger ASM-170: `SPACE [n]` is an MPW listing directive and emits nothing.

GS/OS 6.0.1's BASIC.SYSTEM Main has `SPACE` 236 times (`<TAB>SPACE` and
`<TAB><TAB>SPACE<TAB>2`), next to TITLE and EJECT.  It only puts blank lines
in the listing.  asmiigs stopped at Main:132 with "Unknown instruction or
macro: SPACE", so the BASIC.SYSTEM makefile failed.

Checks:
  - `SPACE`, `SPACE 2` and lowercase `space` assemble and emit no bytes;
  - a symbol named `space` (column 1 `equ`) still works in an operand.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "space" + T + T + "equ" + T + "$20",
    "main" + T + T + "PROC",
    T + T + "nop",
    T + "SPACE",
    T + T + "SPACE" + T + "2",
    T + "TITLE" + T + "'NEXT'",
    T + T + "dc.b" + T + "space",
    T + T + "space" + T + "1",
    T + T + "nop",
    T + T + "ENDP",
    T + T + "END", ""])
WANT = bytes.fromhex("ea 20 ea")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(data: bytes) -> bytes:
    """LCONST bytes of the first segment that has any (skips GLOBAL/LOCAL)."""
    pos = 0
    while pos + 0x2C <= len(data):
        bc = struct.unpack_from("<I", data, pos)[0]
        if bc < 0x2C or bc > len(data) - pos:
            break
        out, p = bytearray(), pos + struct.unpack_from("<H", data, pos + 0x2A)[0]
        while p < pos + bc and data[p] != 0:
            op = data[p]
            if op <= 0xDF:
                out += data[p + 1:p + 1 + op]
                p += 1 + op
            elif op == 0xF2:
                k = struct.unpack_from("<I", data, p + 1)[0]
                out += data[p + 5:p + 5 + k]
                p += 5 + k
            elif op in (0xE6, 0xEF):
                p += 2 + data[p + 1] + 4
            else:
                break
        if out:
            return bytes(out)
        pos += bc
    return b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-space-") as tmp:
        cwd = Path(tmp)
        (cwd / "o.aii").write_bytes(SRC.encode("ascii"))
        r = subprocess.run([str(a.asmiigs), "o.aii", "-o", "o.o"], cwd=cwd,
                           capture_output=True, text=True)
        check("o.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        got = body((cwd / "o.o").read_bytes()) if (cwd / "o.o").is_file() else b""
        check("SPACE, SPACE 2 and space 1 emit nothing; dc.b space is $20",
              got == WANT, got.hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
