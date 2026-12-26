#!/usr/bin/env python3
"""A DCB with a quoted fill repeats the string in the STRING format.  Ledger ASM-167.

GS/OS 6.0.1's SCSIM.Header says `string pascal` and then
`pad dcb.b 20,' '` (twenty spaces of pad after the manager name).  Apple's
listing (scsi.manager.lst, `00021 0021 012001200120`) and the shipped
SCSI.MANAGER hold twenty `01 20` pairs, forty bytes: each copy is the string
' ' as DC.B gives a lone string under STRING PASCAL.  asmiigs wrote twenty
$20 bytes, so everything after the header was 20 bytes early.

Checks (labels' offsets read back with dc.w):
  - STRING PASCAL `dcb.b 3,' '` is 01 20 01 20 01 20;
  - STRING C `dcb.b 2,'x'` is 78 00 78 00; STRING GSOS `dcb.b 2,'y'` is
    01 00 79 01 00 79;
  - STRING ASIS `dcb.b 3,' '` and STRING PASCAL `dcb.b 2,$20` are plain byte
    fills, and a DC.B string after a Pascal DCB keeps its own length byte;
  - the labels after each fill are at the offsets the bytes take.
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
    T + T + "STRING" + T + "PASCAL",
    "a" + T + T + "dcb.b" + T + "3,' '",
    "b" + T + T + "dc.b" + T + "'AB'",
    T + T + "STRING" + T + "C",
    "c" + T + T + "dcb.b" + T + "2,'x'",
    T + T + "STRING" + T + "GSOS",
    "d" + T + T + "dcb.b" + T + "2,'y'",
    T + T + "STRING" + T + "ASIS",
    "e" + T + T + "dcb.b" + T + "3,' '",
    T + T + "STRING" + T + "PASCAL",
    "f" + T + T + "dcb.b" + T + "2,$20",
    "g" + T + T + "dc.w" + T + "b-a,c-a,d-a,e-a,f-a,g-a",
    T + T + "END", ""])
WANT = bytes.fromhex("01 20 01 20 01 20  02 41 42  78 00 78 00  01 00 79 01 00 79"
                     " 20 20 20  20 20"
                     " 06 00 09 00 0d 00 13 00 16 00 18 00")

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
    with tempfile.TemporaryDirectory(prefix="asm-dcbstr-") as tmp:
        cwd = Path(tmp)
        (cwd / "s.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs), "s.aii", "-o", "s.o"], cwd=cwd,
                           capture_output=True, text=True)
        check("s.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        got = body((cwd / "s.o").read_bytes()) if (cwd / "s.o").is_file() else b""
        h = got.hex(" ")
        check("STRING PASCAL dcb.b 3,' ' is three 01 20", got[0:6] == WANT[0:6], h)
        check("a DC.B string after it is 02 41 42", got[6:9] == WANT[6:9], h)
        check("STRING C dcb.b 2,'x' is 78 00 78 00", got[9:13] == WANT[9:13], h)
        check("STRING GSOS dcb.b 2,'y' is 01 00 79 01 00 79", got[13:19] == WANT[13:19], h)
        check("ASIS and a numeric fill are plain bytes", got[19:24] == WANT[19:24], h)
        check("labels follow the bytes (6 9 13 19 22 24)", got[24:] == WANT[24:], h)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
