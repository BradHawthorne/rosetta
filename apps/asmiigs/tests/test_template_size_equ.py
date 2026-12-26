#!/usr/bin/env python3
"""A template EQU whose location terms cancel is a constant under WITH.  Ledger ASM-162.

GS.OS MSDos.equ's tBiosParmBlock template ends with `bpb_size equ *-tBiosParmBlock`.
MSDos.Subs.aii's id_disk says `import bios_parm_block:tBiosParmBlock` /
`with bios_parm_block` / `ldy #bpb_size-1`, and Apple's MSDOS.FST has
`ldy #$0012` there (three times).  ASM-151 keeps a template member that names no
location (`fSetMask equ 7`) a constant under a typed import; any `*` made a
member located, so bpb_size became an offset from bios_parm_block and the
`ldy` relocated to bios_parm_block+$12.  `*` minus the record's own name is a
size: the location terms cancel.

Checks (template tB: s1 ds.w, s2 ds.b, `bsize equ *-tB`, `here equ *`; main
imports bp:tB, `with bp`; bp is 8 bytes in another file, linked after main):
  - `ldy #bsize-1` is `a0 02 00`;
  - `lda s2` is bp+2 and `lda here` is bp+3 (members that are places stay
    offsets from bp).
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
    "tB" + T + T + "Record" + T + "0",
    "s1" + T + T + "ds.w" + T + "1",
    "s2" + T + T + "ds.b" + T + "1",
    "bsize" + T + T + "equ" + T + "*-tB",
    "here" + T + T + "equ" + T + "*",
    T + T + "EndR",
    "main" + T + T + "PROC" + T + "EXPORT",
    T + T + "import" + T + "bp:tB",
    T + T + "with" + T + "bp",
    T + T + "ldy" + T + "#bsize-1",
    T + T + "lda" + T + "s2",
    T + T + "lda" + T + "here",
    T + T + "rtl",
    T + T + "ENDP",
    T + T + "END", ""])
DATA = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "bp" + T + T + "Record" + T + "Export",
    T + T + "ds.b" + T + "8",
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
        dd = struct.unpack_from("<H", data, pos + 0x2A)[0]
        p = pos + dd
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
    with tempfile.TemporaryDirectory(prefix="asm-tsize-") as tmp:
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
        bp = 10   # main is 10 bytes; bp follows it
        check("ldy #bsize-1 is a0 02 00 (a constant, not bp+2)", c[0:3] == b"\xa0\x02\x00",
              c[:10].hex(" "))
        check("lda s2 is bp+2 and lda here is bp+3",
              c[3:9] == b"\xad" + struct.pack("<H", bp + 2) + b"\xad" + struct.pack("<H", bp + 3),
              c[:10].hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
