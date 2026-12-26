#!/usr/bin/env python3
r"""`++` is MPW AsmIIGS's inclusive OR, looser than the shifts.  Ledger ASM-169.

GS/OS 6.0.1's DOS3.3.FST builds copy_tbl, one bit per FCR word, as
`dc.w 0 ++ no_copy << 0 ++ no_copy << 1 ++ ... ++ copy << 15` over
backslash-continued lines; Apple's DOS3.3.FST holds $E418 and $00FC there.
asmiigs read `++` as `+` and a unary `+` at the additive level, above `<<`, so
`1<<3 ++ 1<<15` was 1 << (3+1) << 15, zero in sixteen bits, and `3++5` was 8.

Checks:
  - `dc.w 3++5` is 7 and `dc.w $F0++$0F` is $FF (OR, not add);
  - `dc.w 1<<3++1<<15` and `dc.w 0 ++ copy << 3 ++ copy << 15` are $8008;
  - copy_tbl's continued form (tabs, `++<TAB>\`, `<TAB><TAB>copy<TAB><TAB><< 3`)
    is $8008;
  - `dc.w 1+ +2` (spaced) is still 3, and `dc.w 6--3` is still 5 (ASM-127 XOR);
  - `dc.w $1000++$2000--$FFFF` is $CFFF: `++` and `--` are one level, left to
    right (SCSI Filter status `and #dvc_online++dvc_switch--$ffff` is 29 FF CF in
    Apple's SCSICD.DRIVER).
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
    "copy" + T + T + "equ" + T + "1",
    "no_copy" + T + "equ" + T + "0",
    "main" + T + T + "PROC",
    T + T + "dc.w" + T + "3++5",
    T + T + "dc.w" + T + "$F0++$0F",
    T + T + "dc.w" + T + "1<<3++1<<15",
    T + T + "dc.w" + T + "0 ++ copy << 3 ++ copy << 15",
    T + "dc.w 0" + T + T + T + T + "++" + T + "\\" + T + T + "M-%",
    T + T + "no_copy" + T + T + "<< 0" + T + "++" + T + "\\" + T + "fcr_ref_num",
    T + T + "copy" + T + T + "<< 3" + T + "++" + T + "\\" + T + "fcr_fst_id",
    T + T + "copy" + T + T + "<< 15" + T + T + ";" + T + "fcr_aux",
    T + T + "dc.w" + T + "1+ +2",
    T + T + "dc.w" + T + "6--3",
    T + T + "dc.w" + T + "$1000++$2000--$FFFF",
    T + T + "ENDP",
    T + T + "END", ""])
WANT = bytes.fromhex("07 00 ff 00 08 80 08 80 08 80 03 00 05 00 ff cf")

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
    with tempfile.TemporaryDirectory(prefix="asm-mpwor-") as tmp:
        cwd = Path(tmp)
        (cwd / "o.aii").write_bytes(SRC.encode("ascii"))
        r = subprocess.run([str(a.asmiigs), "o.aii", "-o", "o.o"], cwd=cwd,
                           capture_output=True, text=True)
        check("o.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        got = body((cwd / "o.o").read_bytes()) if (cwd / "o.o").is_file() else b""
        h = got.hex(" ")
        check("3++5 is 7 and $F0++$0F is $FF", got[0:4] == WANT[0:4], h)
        check("1<<3++1<<15 is $8008", got[4:6] == WANT[4:6], h)
        check("0 ++ copy << 3 ++ copy << 15 is $8008", got[6:8] == WANT[6:8], h)
        check("copy_tbl's continued form is $8008", got[8:10] == WANT[8:10], h)
        check("1+ +2 is 3 and 6--3 is 5", got[10:14] == WANT[10:14], h)
        check("$1000++$2000--$FFFF is $CFFF (left to right)", got[14:16] == WANT[14:16], h)
        check("nothing else", got == WANT, h)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
