#!/usr/bin/env python3
"""A constant first, then `+` an import, still relocates.  Ledger ASM-166.

asmiigs decides an expression's relocation from its leading symbol, so an
operand that starts with a constant -- a number, or a record field -- and adds
an import assembled as the bare constant.  GS.OS's SCSI drivers say
`lda |inq.group\\` / `+internal_buff` (Filter startup, Driver Mgmt, Command
Table); Apple's SCSICD.DRIVER reads internal_buff+$26 there, asmiigs read
$0026.  `X+$26` already relocated.

Checks (X imported; rec.f is $26 in `rec RECORD 0`), linked after a module
that puts X at $0100 beyond main's code:
  - `dc.w $26+X`, `lda |rec.f+X`, `lda $1026+X` and `lda $26+X` read X+$26,
    X+$26, X+$1026 and X+$26 (the last one absolute, three bytes, as `X+$26`);
  - `dc.w X+$26` is unchanged;
  - `dc.w 4-2` stays the constant 2.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
MAIN = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    T + T + "IMPORT" + T + "X",
    "rec" + T + T + "RECORD" + T + "0",
    "pad" + T + T + "ds.b" + T + "$26",
    "f" + T + T + "ds.b" + T + "1",
    T + T + "ENDR",
    "main" + T + T + "PROC" + T + "EXPORT",
    T + T + "dc.w" + T + "$26+X",
    T + T + "lda" + T + T + "|rec.f+X",
    T + T + "lda" + T + T + "$1026+X",
    T + T + "lda" + T + T + "$26+X",
    T + T + "dc.w" + T + "X+$26",
    T + T + "dc.w" + T + "4-2",
    T + T + "ENDP",
    T + T + "END", ""])
DATA = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "d" + T + T + "PROC" + T + "EXPORT",
    T + T + "ds.b" + T + "$100",
    T + T + "ENDP",
    "X" + T + T + "PROC" + T + "EXPORT",
    T + T + "ds.b" + T + "2",
    T + T + "ENDP",
    T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def code(data: bytes) -> bytes:
    out, pos = bytearray(), 0
    while pos + 0x2C <= len(data):
        bc = struct.unpack_from("<I", data, pos)[0]
        if bc < 0x2C or bc > len(data) - pos:
            break
        p = pos + struct.unpack_from("<H", data, pos + 0x2A)[0]
        while p < pos + bc and data[p] != 0:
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
        pos += bc
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-constimport-") as tmp:
        cwd = Path(tmp)
        (cwd / "m.aii").write_text(MAIN, encoding="ascii", newline="\n")
        (cwd / "d.aii").write_text(DATA, encoding="ascii", newline="\n")
        for n in ("m", "d"):
            r = subprocess.run([str(a.asmiigs), f"{n}.aii", "-o", f"{n}.o"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{n}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        r = subprocess.run([str(a.linkiigs), "--load-file", "m.o", "d.o", "-o", "x"], cwd=cwd,
                           capture_output=True, text=True)
        check("links", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        c = code((cwd / "x").read_bytes()) if (cwd / "x").is_file() else b""
        main_len = 2 + 3 + 3 + 3 + 2 + 2
        x = main_len + 0x100
        w = lambda v: struct.pack("<H", v & 0xFFFF)   # noqa: E731
        want = (w(x + 0x26) + b"\xad" + w(x + 0x26) + b"\xad" + w(x + 0x1026) +
                b"\xad" + w(x + 0x26) + w(x + 0x26) + w(2))
        check("dc.w $26+X is X+$26", c[0:2] == want[0:2], c[:main_len].hex(" "))
        check("lda |rec.f+X is lda X+$26", c[2:5] == want[2:5], c[:main_len].hex(" "))
        check("lda $1026+X is lda X+$1026", c[5:8] == want[5:8], c[:main_len].hex(" "))
        check("lda $26+X is absolute lda X+$26", c[8:11] == want[8:11], c[:main_len].hex(" "))
        check("dc.w X+$26 unchanged, dc.w 4-2 is 2", c[11:15] == want[11:15],
              c[:main_len].hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
