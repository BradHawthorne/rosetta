#!/usr/bin/env python3
r"""After tabs, a spaced operator continues the expression.  Ledger ASM-168.

GS/OS 6.0.1's DOS3.3.FST writes its parameter tables as
`dc.w entry_num<TAB><TAB>- g<TAB>+ dec` and `dc.w @no_copy<TAB><TAB>++ @dec`,
and its copy_tbl as backslash-continued lines `dc.w 0<TAB><TAB><TAB><TAB>++<TAB>\`
/ `<TAB><TAB>copy<TAB><TAB><< 3<TAB>++<TAB>\` ...  asmiigs took two tabs, or a
tab before `<<`, as the start of a comment: the tables held `entry_num` alone
(Apple's DOS3.3.FST holds the offset from `g` with $8000 ORed in) and
copy_tbl was zero (Apple: $E418, $00FC).  general.aii's `asl a<TAB><TAB>-----XX-`
bit pictures are still comments.

Checks (g at 6, entry_num at 6, eof at 8, dec = $8000, copy = 1):
  - `dc.w entry_num<TAB><TAB>- g<TAB>+ dec` is $8000;
  - `dc.w eof+2<TAB><TAB>- g` is 4, and `dc.w eof<TAB><TAB>- g` is 2;
  - `dc.w 2<TAB>...<TAB>+<TAB>\` / `<TAB><TAB>copy<TAB><TAB>+ 4` is 7 (an operand that
    ends in an operator goes on across the tabs; copy_tbl's `++` is ASM-169);
  - `lda eof<TAB><TAB>-----XX-` is `lda eof` (the bit picture is a comment);
  - `dc.w eof<TAB><TAB>-yes` reads `eof` (ASM-71: a sign glued to a name never
    defined starts a comment).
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
    "dec" + T + T + "equ" + T + "$8000",
    "copy" + T + T + "equ" + T + "1",
    "no_copy" + T + "equ" + T + "0",
    "main" + T + T + "PROC",
    T + T + "dc.w" + T + "1,2,3",
    "g",
    "entry_num" + T + "dc.w" + T + "0",
    "eof" + T + T + "dc.w" + T + "0",
    T + "dc.w entry_num" + T + T + "- g" + T + "+ dec" + T + ";entry_num",
    T + "dc.w eof+2" + T + T + "- g",
    T + "dc.w eof" + T + T + "- g",
    T + "dc.w 2" + T + T + T + T + "+" + T + "\\" + T + T + "M-%",
    T + T + "copy" + T + T + "+ 4" + T + T + ";" + T + "seven",
    T + T + "lda" + T + "eof" + T + T + "-----XX-",
    T + T + "dc.w" + T + "eof" + T + T + "-yes",
    T + T + "ENDP",
    T + T + "END", ""])
# 1 2 3 | entry_num 0 | eof 0 | $8000 | 4 | 2 | 7 | lda eof (relocatable 8) | eof
WANT = bytes.fromhex("01 00 02 00 03 00 00 00 00 00 00 80 04 00 02 00 07 00 ad 08 00 08 00")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(data: bytes) -> bytes:
    """LCONST bytes of the first segment that has any (skips GLOBAL/LOCAL and relocations)."""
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
    with tempfile.TemporaryDirectory(prefix="asm-tabop-") as tmp:
        cwd = Path(tmp)
        (cwd / "t.aii").write_bytes(SRC.encode("ascii"))
        r = subprocess.run([str(a.asmiigs), "t.aii", "-o", "t.o"], cwd=cwd,
                           capture_output=True, text=True)
        out = r.stdout + r.stderr
        check("t.aii assembles", r.returncode == 0, out.strip()[-200:])
        got = body((cwd / "t.o").read_bytes()) if (cwd / "t.o").is_file() else b""
        h = got.hex(" ")
        check("entry_num<TAB><TAB>- g<TAB>+ dec is $8000", got[10:12] == WANT[10:12], h)
        check("eof+2<TAB><TAB>- g is 4, eof<TAB><TAB>- g is 2", got[12:16] == WANT[12:16], h)
        check("dc.w 2 ... + (continued) copy + 4 is 7", got[16:18] == WANT[16:18], h)
        check("lda eof<TAB><TAB>-----XX- is lda eof", got[18:21] == WANT[18:21], h)
        check("eof<TAB><TAB>-yes reads eof, no import of yes",
              got[21:23] == WANT[21:23] and "yes" not in out, h + " " + out.strip()[-120:])
        check("nothing else", got == WANT, h)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
