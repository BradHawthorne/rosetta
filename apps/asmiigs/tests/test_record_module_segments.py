#!/usr/bin/env python3
"""A data record at file level is its own segment, as PROC is.  Ledger ASM-161.

MPW AsmIIGS writes each module -- PROC, and a data record (`name RECORD EXPORT`,
`RECORD ENTRY`, a RECORD with no origin) -- as its own segment, so a library
link takes only the records the code names.  GS.OS make.MSDos builds MSDos.lib
from MSDos.Calls, MSDos.Subs and MSDos.Data; MSDos.Data.aii is ~90 records, and
Apple's MSDOS.FST holds only the referenced ones, each beside the code whose
reference pulled it: 10,068 bytes of code where the whole block made 11,038.
asmiigs put every record into the segment open at the time (~MAIN there).

A record opened inside a PROC body stays in that PROC's segment: it shares the
PROC's local labels (AutoLogon.aii's `lookup record` names StartTools'
`entity`; asmiigs_data_record_scope).

Checks:
  - one file (main PROC, records `used` and `unused`, PROC `inner` holding
    `lk record`): segments ~MAIN, main, used, unused, inner -- `lk` is not one;
  - main's `lda used.f2`, `lda f2` and `lda used` name `used` at +2, +2, +0 as
    same-file INTERSEGs, and the linked file reads them so;
  - a library made of the records, linked after a caller of `used` only, holds
    $1111 $2222 and not `unused`'s $3333.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
ONE = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "main" + T + T + "PROC" + T + "EXPORT",
    T + T + "lda" + T + "used.f2",
    T + T + "lda" + T + "f2",
    T + T + "lda" + T + "used",
    T + T + "rtl",
    T + T + "ENDP",
    "used" + T + T + "Record" + T + "Export",
    "f1" + T + T + "dc.w" + T + "$1111",
    "f2" + T + T + "dc.w" + T + "$2222",
    "unused" + T + T + "Record" + T + "Export",
    "g1" + T + T + "dc.w" + T + "$3333",
    "inner" + T + T + "PROC",
    "lb" + T + T + "ds.b" + T + "2",
    "ent" + T + T + "ds.b" + T + "2",
    "lk" + T + T + "record",
    T + T + "dc.w" + T + "ent",
    T + T + "endr",
    T + T + "END", ""])
CALLER = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "main" + T + T + "PROC" + T + "EXPORT",
    T + T + "import" + T + "used",
    T + T + "lda" + T + "used",
    T + T + "rtl",
    T + T + "ENDP",
    T + T + "END", ""])
DATA = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "used" + T + T + "Record" + T + "Export",
    T + T + "dc.w" + T + "$1111,$2222",
    "unused" + T + T + "Record" + T + "Export",
    T + T + "dc.w" + T + "$3333",
    T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(data: bytes):
    out, pos = [], 0
    while pos + 0x2C <= len(data):
        bc = struct.unpack_from("<I", data, pos)[0]
        if bc < 0x2C or bc > len(data) - pos:
            break
        dn, dd = struct.unpack_from("<HH", data, pos + 0x28)
        n = data[pos + dn + 10]
        name = data[pos + dn + 11:pos + dn + 11 + n].decode("latin-1")
        body, p = bytearray(), pos + dd
        while p < pos + bc and data[p] != 0:
            op = data[p]
            if op == 0xF2:
                k = struct.unpack_from("<I", data, p + 1)[0]
                body += data[p + 5:p + 5 + k]
                p += 5 + k
            elif op <= 0xDF:
                body += data[p + 1:p + 1 + op]
                p += 1 + op
            else:
                break
        out.append((name, bytes(body)))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-recseg-") as tmp:
        cwd = Path(tmp)
        (cwd / "one.aii").write_text(ONE, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs), "one.aii", "-o", "one.o"], cwd=cwd,
                           capture_output=True, text=True)
        check("one.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        obj = (cwd / "one.o").read_bytes() if (cwd / "one.o").is_file() else b""
        names = [n for n, _ in segments(obj)]
        check("segments are ~MAIN, main, used, unused, inner (lk stays in inner)",
              names == ["~MAIN", "main", "used", "unused", "inner"], str(names))
        r = subprocess.run([str(a.linkiigs), "--load-file", "one.o", "-o", "one.load"], cwd=cwd,
                           capture_output=True, text=True)
        check("one.o links", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        load = (cwd / "one.load").read_bytes() if (cwd / "one.load").is_file() else b""
        code = b"".join(b for _, b in segments(load))
        at = code.find(b"\x11\x11\x22\x22")
        want = b"".join(b"\xad" + struct.pack("<H", at + d) for d in (2, 2, 0))
        check("lda used.f2 / lda f2 / lda used read used+2, used+2, used",
              at > 0 and code[:9] == want, f"{code[:9].hex(' ')} used at {at}")

        (cwd / "c.aii").write_text(CALLER, encoding="ascii", newline="\n")
        (cwd / "d.aii").write_text(DATA, encoding="ascii", newline="\n")
        mk = ("app ƒ c.aii.obj d.lib\n\tlinkIIGS -t $B3 c.aii.obj -lib d.lib -o app\n"
              "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
              "d.aii.obj ƒ d.aii\n\tasmIIGS d.aii -o d.aii.obj\n"
              "d.lib ƒ d.aii.obj\n\tmakelibIIGS -l d.lib -r d.aii.obj\n")
        (cwd / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "app", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        app = (cwd / "app").read_bytes() if (cwd / "app").is_file() else b""
        body = b"".join(b for _, b in segments(app))
        msg = (r.stderr + r.stdout).strip()[-200:]
        check("the library link takes `used` ($1111 $2222)",
              r.returncode == 0 and b"\x11\x11\x22\x22" in body, msg)
        check("and not `unused` ($3333)", bool(body) and b"\x33\x33" not in body, body.hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
