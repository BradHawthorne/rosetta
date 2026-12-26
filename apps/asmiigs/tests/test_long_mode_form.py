#!/usr/bin/env python3
"""`long` with no operand or a mode letter is the REP, not four-byte data.  Ledger ASM-165.

The directive table holds `LONG` twice, as four-byte data (DIR_DL4) and as
ORCA's mode form (DIR_ORCA_LONG), and since ASM-24 the first row wins.  So
the disambiguation in directives.c never ran: a bare `long` was data with
nothing to store and emitted nothing, and `long m` stored the value of a
symbol `m` (an implicit import).  M16.Util's and the GS.OS copies' `long`
are `rep #%00110000` / longa on / longi on, the pair of ASM-164's `short`.

Checks (after `short`, so both widths start 8-bit):
  - `long` is c2 30 and the `ldx #5` after it is 16-bit (a2 05 00);
  - `long m` is c2 20 and `ldx #5` stays 8-bit; `long m,x` is c2 30;
  - `fld LONG $11223344` (labelled) and `long $55667788` are four-byte data.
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
    T + T + "short", T + T + "long", T + T + "ldx" + T + "#5",
    T + T + "short", T + T + "long" + T + "m", T + T + "ldx" + T + "#5",
    T + T + "long" + T + "m,x", T + T + "ldx" + T + "#5",
    "fld" + T + T + "LONG" + T + "$11223344",
    T + T + "long" + T + "$55667788",
    T + T + "END", ""])
WANT = bytes.fromhex("e2 30 c2 30 a2 05 00 e2 30 c2 20 a2 05 c2 30 a2 05 00"
                     " 44 33 22 11 88 77 66 55")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(data: bytes) -> bytes:
    if len(data) < 0x2C:
        return b""
    out, p = bytearray(), struct.unpack_from("<H", data, 0x2A)[0]
    while p < len(data) and data[p] != 0:
        op = data[p]
        if op == 0xF2:
            k = struct.unpack_from("<I", data, p + 1)[0]
            out += data[p + 5:p + 5 + k]
            p += 5 + k
        elif op <= 0xDF:
            out += data[p + 1:p + 1 + op]
            p += 1 + op
        else:
            break
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-longmode-") as tmp:
        cwd = Path(tmp)
        (cwd / "l.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs), "l.aii", "-o", "l.o"], cwd=cwd,
                           capture_output=True, text=True)
        out = r.stdout + r.stderr
        check("l.aii assembles", r.returncode == 0, out.strip()[-200:])
        check("no implicit import of m or x", "External reference" not in out, out.strip()[-200:])
        got = body((cwd / "l.o").read_bytes()) if (cwd / "l.o").is_file() else b""
        check("bare long is c2 30, ldx #5 then 16-bit", got[2:7] == WANT[2:7], got.hex(" "))
        check("long m is c2 20 (x stays 8-bit), long m,x is c2 30", got[9:18] == WANT[9:18],
              got.hex(" "))
        check("labelled LONG and long $55667788 are four-byte data", got[18:] == WANT[18:],
              got.hex(" "))
        check("nothing else", got == WANT, got.hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
