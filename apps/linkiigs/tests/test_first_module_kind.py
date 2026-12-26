#!/usr/bin/env python3
"""A load segment takes the whole KIND of its first module in input order.  Ledger LNK-65.

MPW LinkIIGS gives a load segment the KIND of its first module (ASM-123), the segment type
included.  GS.OS FSTs/DOS3.3/DOS3.3.FST opens with the `param.records` records
(`get_file_info0 record`, `dsect 0`, no export): data modules that place no bytes, KIND $4001
(ASM-172).  Apple's Disk_3 SYSTEM/FSTS/DOS3.3.FST `main` is KIND $4001, in its header and in
its ~ExpressLoad copy.  linkiigs took only the attribute byte, and only from the first input
that places bytes (LNK-28, LNK-48): fst_header, $0000.

asmiigs's implicit ~MAIN is not an MPW module; when it places no bytes (empty, or only
`export name: equ`, LNK-48) it is still skipped.

Checks (one object, linked with no -lseg):
  * `tmpl record` (equates only), then `main PROC`: KIND $4001;
  * `pub record export` (equates only), then `main PROC`: KIND $0001;
  * `main PROC EXPORT`, then `tmpl record`: KIND $0000;
  * `max_cmd equ 5 / export max_cmd` in ~MAIN, then `main PROC`: KIND $4000 (LNK-48);
  * every output holds the same code bytes, a9 3412 6b.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
HEAD = [T + T + "MACHINE" + T + "M65816"]
MAIN = ["main" + T + T + "PROC", T + T + "LONGA" + T + "ON", T + T + "lda" + T + "#$1234",
        T + T + "rtl", T + T + "ENDP"]
MAIN_EXP = ["main" + T + T + "PROC" + T + "EXPORT"] + MAIN[1:]
TMPL = ["tmpl" + T + T + "record", "fld" + T + T + "equ" + T + "0", T + T + "endr"]
PUB = ["pub" + T + T + "record" + T + "export", "pfld" + T + T + "equ" + T + "0", T + T + "endr"]
EQU = [T + T + "export" + T + "max_cmd", "max_cmd" + T + T + "equ" + T + "5"]
CASES = [
    ("private record first", HEAD + TMPL + MAIN, 0x4001),
    ("exported record first", HEAD + PUB + MAIN, 0x0001),
    ("PROC EXPORT first", HEAD + MAIN_EXP + TMPL, 0x0000),
    ("equate-only ~MAIN first", HEAD + EQU + MAIN, 0x4000),
]

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_segment(data: bytes) -> tuple[int, bytes]:
    """(KIND, bytes of its LCONST and CONST records) of the first OMF v2 segment."""
    if len(data) < 0x2C:
        return -1, b""
    kind = struct.unpack_from("<H", data, 0x14)[0]
    disp = struct.unpack_from("<H", data, 0x2A)[0]
    pos, out = disp, bytearray()
    while pos < len(data):
        op = data[pos]
        if op == 0xF2:
            n = struct.unpack_from("<I", data, pos + 1)[0]
            out += data[pos + 5:pos + 5 + n]
            pos += 5 + n
        elif 0x01 <= op <= 0xDF:
            out += data[pos + 1:pos + 1 + op]
            pos += 1 + op
        elif op == 0xE6:   # GLOBAL
            pos += 1 + 1 + data[pos + 1] + 4
        else:
            break
    return kind, bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-firstkind-") as t:
        td = Path(t)
        for i, (label, lines, want) in enumerate(CASES):
            s, o, out = td / f"c{i}.aii", td / f"c{i}.obj", td / f"c{i}.out"
            s.write_text("\n".join(lines + [T + T + "END", ""]), encoding="ascii")
            r = subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True)
            if r.returncode != 0:
                check(f"{label}: assembles", False, (r.stdout + r.stderr).strip()[:200])
                continue
            r = subprocess.run([lnk, str(o), "-o", str(out)], capture_output=True, text=True)
            if r.returncode != 0 or not out.is_file():
                check(f"{label}: links", False, (r.stdout + r.stderr).strip()[:200])
                continue
            kind, code = first_segment(out.read_bytes())
            check(f"{label}: KIND ${want:04X}", kind == want, f"${kind:04X}")
            check(f"{label}: code a934126b", code == bytes.fromhex("a934126b"), code.hex())
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
