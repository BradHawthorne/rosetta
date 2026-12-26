#!/usr/bin/env python3
"""A `\\` continuation keeps two words apart.  Ledger ASM-163.

GS.OS's generic SCSI driver (SCSI Filter open and its siblings) writes
    IF          character_dvc = true\\
    AND         block_dvc = false       THEN
filestack joins a continued line and drops the next line's indentation, so the
condition read `character_dvc = trueAND block_dvc = false`: `trueAND` is one
unknown name and the IF was taken for the CD and tape drivers, whose flags make
it false.  Its ELSE arm holds Apple's placeholder `Insert Your Code Here.`, and
make.cd.driver, make.Tape.Driver and the SCSI .make files failed there; the HD
build (type 0) silently dropped its block-device code instead.  A blank goes
between two word characters; an operator at either side (`lda |a+\\` /
`b.c`) still joins with none.

Checks (c equ 0, b equ 1, true equ 1, false equ 0):
  - `IF c = true\\` / `AND b = false THEN` is false;
  - `IF c = 0\\` / `AND b = true THEN` is true;
  - `IF c = true\\` / `OR b = true THEN` is true;
  - `dc.w x+\\` / `y` is x+y and `dc.w x\\` / `+y` too (no blank needed);
  - an unindented continuation (`dc.w xy\\` / `z` at column 0) still joins
    as `xyz`.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\n".join([
    "true\t\tequ\t1", "false\t\tequ\t0", "c\t\tequ\t0", "b\t\tequ\t1",
    "x\t\tequ\t$10", "y\t\tequ\t$03", "xyz\t\tequ\t$77",
    "\t\tIF\t\tc = true\\", "\t\tAND\t\tb = false\t\tTHEN", "\t\tdc.b\t$A1", "\t\tENDIF",
    "\t\tIF\t\tc = 0\\", "\t\tAND\t\tb = true\t\tTHEN", "\t\tdc.b\t$A2", "\t\tENDIF",
    "\t\tIF\t\tc = true\\", "\t\tOR\t\tb = true\t\tTHEN", "\t\tdc.b\t$A3", "\t\tENDIF",
    "\t\tdc.w\tx+\\", "\t\t\ty",
    "\t\tdc.w\tx\\", "\t\t\t+y",
    "\t\tdc.w\txy\\", "z",
    "\t\tEND", ""])
WANT = bytes([0xA2, 0xA3, 0x13, 0x00, 0x13, 0x00, 0x77, 0x00])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(data: bytes) -> bytes:
    if len(data) < 0x2C:
        return b""
    dd = struct.unpack_from("<H", data, 0x2A)[0]
    out, p = bytearray(), dd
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
    with tempfile.TemporaryDirectory(prefix="asm-contword-") as tmp:
        cwd = Path(tmp)
        (cwd / "c.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs), "c.aii", "-o", "c.o"], cwd=cwd,
                           capture_output=True, text=True)
        check("c.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        got = body((cwd / "c.o").read_bytes()) if (cwd / "c.o").is_file() else b""
        check("IF c = true\\ / AND b = false is false ($A1 absent)", got[:1] != b"\xa1",
              got.hex(" "))
        check("the AND-true and OR-true IFs are taken ($A2 $A3)", got[:2] == b"\xa2\xa3",
              got.hex(" "))
        check("x+\\ / y and x\\ / +y are $0013", got[2:6] == b"\x13\x00\x13\x00", got.hex(" "))
        check("xy\\ / z at column 0 is xyz ($0077)", got[6:8] == b"\x77\x00", got.hex(" "))
        check("nothing else", got == WANT, got.hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
