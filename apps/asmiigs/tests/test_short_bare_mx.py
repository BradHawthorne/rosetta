#!/usr/bin/env python3
"""`short` with no operand is both m and x.  Ledger ASM-164.

M16.Util's `short` (renamed `shortmx` in its v2.0R7) and the GS.OS copies
(Common/BLaunch.Macros, DOS3.3 my.all.macros, GQuit.Macros.src) are
`sep #%00110000` / longa off / longi off.  asmiigs's built-in ORCA `short`
took an empty operand as m alone.  GS.OS SCSI Filter startup says `short` /
`ldx #$0005` (five bytes, "best done 8 bit"), and Apple's SCSICD.DRIVER holds
`sep #$30` / `ldx #$05`; asmiigs gave `sep #$20` and a 16-bit `ldx`, one byte
long.

Checks:
  - `short` is e2 30, and the `ldx #5` after it is a2 05;
  - `short ; comment` is e2 30;
  - `short m` is e2 20 (ldx stays 16-bit), `short x` e2 10, `short m,x` e2 30.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CASES = [
    ("short", "\t\tshort", b"\xe2\x30\xa2\x05"),
    ("short ; comment", "\t\tshort\t\t; 8 bit", b"\xe2\x30\xa2\x05"),
    ("short m", "\t\tshort\tm", b"\xe2\x20\xa2\x05\x00"),
    ("short x", "\t\tshort\tx", b"\xe2\x10\xa2\x05"),
    ("short m,x", "\t\tshort\tm,x", b"\xe2\x30\xa2\x05"),
]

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
    with tempfile.TemporaryDirectory(prefix="asm-shortmx-") as tmp:
        cwd = Path(tmp)
        for i, (label, line, want) in enumerate(CASES):
            src = "\t\tMACHINE\tM65816\n" + line + "\n\t\tldx\t#5\n\t\tEND\n"
            (cwd / f"s{i}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"s{i}.aii", "-o", f"s{i}.o"], cwd=cwd,
                               capture_output=True, text=True)
            got = body((cwd / f"s{i}.o").read_bytes()) if (cwd / f"s{i}.o").is_file() else b""
            check(f"`{label}` / ldx #5 is {want.hex(' ')}", r.returncode == 0 and got == want,
                  got.hex(" ") or (r.stdout + r.stderr).strip()[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
