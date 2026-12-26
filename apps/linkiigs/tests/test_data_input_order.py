#!/usr/bin/env python3
"""A DATA segment is placed in input order, beside the code around it.  Ledger LNK-64.

MPW LinkIIGS does not move data modules after the code.  Apple's Installer `main` holds
GSOString's GSTRERRORCODE, a data module (KIND $0001 in Apple's A.U.G/Installer/Objects/
GSOString.lib; GString.lib:108 `GStrErrorCode Record Export`), at offset 955 between code
modules, in the library order LNK-41 measured.  linkiigs sorted every DATA input after every
CODE input, so a data module written first in its source was placed after all the code.

Checks (one load segment, no -lseg):
  * `tbl DATA / dc.w $1111` then `main START / lda tbl / rtl`: tbl at 0, main at 2,
    body 1111 ad0000 6b;
  * code, data, code: `a START / rtl`, `d DATA / dc.w $2222`, `b START / lda d / rtl`:
    body 6b 2222 ad0100 6b (d stays between a and b).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
DATA_FIRST = "\n".join([
    T + "MACHINE" + T + "M65816",
    "tbl" + T + "DATA",
    T + "dc.w" + T + "$1111",
    T + "END",
    "main" + T + "START",
    T + "lda" + T + "tbl",
    T + "rtl",
    T + "END", ""])
DATA_MIDDLE = "\n".join([
    T + "MACHINE" + T + "M65816",
    "a" + T + "START",
    T + "rtl",
    T + "END",
    "d" + T + "DATA",
    T + "dc.w" + T + "$2222",
    T + "END",
    "b" + T + "START",
    T + "lda" + T + "d",
    T + "rtl",
    T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(data: bytes) -> bytes:
    """The first segment's bytes: its LCONST ($F2) and CONST ($01-$DF) records, in order."""
    if len(data) < 0x2C:
        return b""
    disp = struct.unpack_from("<H", data, 0x2A)[0]
    pos, out = disp, bytearray()
    while pos < len(data):
        op = data[pos]
        if op == 0x00:
            break
        if op == 0xF2:
            n = struct.unpack_from("<I", data, pos + 1)[0]
            out += data[pos + 5:pos + 5 + n]
            pos += 5 + n
        elif 0x01 <= op <= 0xDF:
            out += data[pos + 1:pos + 1 + op]
            pos += 1 + op
        elif op == 0xE6:   # GLOBAL: name, length word, type, private
            pos += 1 + 1 + data[pos + 1] + 4
        elif op == 0xF5:   # cRELOC
            pos += 7
        elif op == 0xF6:   # cINTERSEG
            pos += 8
        elif op == 0xE2:   # RELOC
            pos += 11
        elif op == 0xE3:   # INTERSEG
            pos += 15
        else:
            break
    return bytes(out)


def link(asm: str, lnk: str, td: Path, name: str, src: str):
    s, o, out = td / f"{name}.aii", td / f"{name}.obj", td / f"{name}.out"
    s.write_text(src, encoding="ascii")
    a = subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True)
    if a.returncode != 0:
        return None, a.stdout + a.stderr
    r = subprocess.run([lnk, str(o), "-o", str(out)], capture_output=True, text=True)
    if r.returncode != 0 or not out.is_file():
        return None, r.stdout + r.stderr
    return out.read_bytes(), ""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        td = Path(tmp)
        out, err = link(a.asmiigs, a.linkiigs, td, "first", DATA_FIRST)
        check("data first links", out is not None, err.strip()[:200])
        if out is not None:
            want = bytes.fromhex("1111ad00006b")
            got = body(out)
            check("data first: tbl at 0, main at 2", got == want, f"{got.hex()} want {want.hex()}")
        out, err = link(a.asmiigs, a.linkiigs, td, "middle", DATA_MIDDLE)
        check("data middle links", out is not None, err.strip()[:200])
        if out is not None:
            want = bytes.fromhex("6b2222ad01006b")
            got = body(out)
            check("data middle: d between a and b", got == want, f"{got.hex()} want {want.hex()}")
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
