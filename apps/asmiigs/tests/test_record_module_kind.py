#!/usr/bin/env python3
"""A file-level data record is a DATA module: KIND $0001, private unless exported.  Ledger ASM-172.

ASM-161 made each file-level data record (`name RECORD EXPORT`, `RECORD ENTRY`, a RECORD with no
origin) its own segment, but with a code KIND ($0000).  MPW AsmIIGS writes it as data: Apple's
A.U.G/Installer/Objects/GSOString.lib holds GString.lib:108 `GStrErrorCode Record Export` as
segment GSTRERRORCODE, KIND $0001.  A record nothing exports is private, as a plain PROC is
(ASM-77): GS.OS FSTs/DOS3.3 opens with the `param.records` records (`get_file_info0 record`,
`dsect 0`, no export), and Apple's DOS3.3.FST `main` is KIND $4001, the KIND of that first module
(LNK-65).

Checks (one file):
  * `pub Record Export` -> $0001; `priv Record` -> $4001; `ent Record Entry` -> $4001;
  * `main PROC` -> $4000 and `exp PROC EXPORT` -> $0000, as before;
  * `tmpl Record 0` (an offset template) opens no segment;
  * with Apple's source tree present: GString.lib assembles with GStrErrorCode at Apple's KIND.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "pub" + T + T + "Record" + T + "Export",
    T + T + "dc.w" + T + "$1111",
    T + T + "endr",
    "priv" + T + T + "Record",
    T + T + "dc.w" + T + "$2222",
    T + T + "endr",
    "ent" + T + T + "Record" + T + "Entry",
    T + T + "dc.w" + T + "$3333",
    T + T + "endr",
    "tmpl" + T + T + "Record" + T + "0",
    "fld" + T + T + "ds.w" + T + "1",
    T + T + "endr",
    "main" + T + T + "PROC",
    T + T + "lda" + T + "pub",
    T + T + "lda" + T + "priv",
    T + T + "lda" + T + "ent",
    T + T + "rtl",
    T + T + "ENDP",
    "exp" + T + T + "PROC" + T + "EXPORT",
    T + T + "rtl",
    T + T + "ENDP",
    T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def kinds(data: bytes) -> dict[str, int]:
    """Segment name (upper case) -> KIND, for each OMF v2 segment."""
    out, pos = {}, 0
    while pos + 0x2C <= len(data):
        bytecnt = struct.unpack_from("<I", data, pos)[0]
        if bytecnt < 0x2C:
            break
        kind = struct.unpack_from("<H", data, pos + 0x14)[0]
        disp = struct.unpack_from("<H", data, pos + 0x28)[0]
        n = data[pos + disp + 10]
        name = data[pos + disp + 11:pos + disp + 11 + n].decode("latin-1")
        out[name.upper()] = kind
        pos += bytecnt
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--gsos-src", default=os.environ.get("GSOS_SRC") or str(
        Path(__file__).resolve().parents[3] / "external" / "GSOS_6.0.1_source"))
    a = ap.parse_args()
    asm = str(Path(a.asmiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-reckind-") as t:
        td = Path(t)
        (td / "r.aii").write_text(SRC, encoding="ascii")
        r = subprocess.run([asm, str(td / "r.aii"), "-o", str(td / "r.obj")],
                           capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[:200])
        k = kinds((td / "r.obj").read_bytes()) if (td / "r.obj").is_file() else {}
        for name, want in (("PUB", 0x0001), ("PRIV", 0x4001), ("ENT", 0x4001),
                           ("MAIN", 0x4000), ("EXP", 0x0000)):
            got = k.get(name)
            check(f"{name} KIND ${want:04X}", got == want,
                  "missing" if got is None else f"${got:04X}")
        check("TMPL opens no segment", "TMPL" not in k, str(sorted(k)))

        src = Path(a.gsos_src) / "A.U.G" / "Installer" / "GString.lib"
        lib = Path(a.gsos_src) / "A.U.G" / "Installer" / "Objects" / "GSOString.lib"
        if src.is_file() and lib.is_file():
            (td / "GString.aii").write_bytes(src.read_bytes())
            r = subprocess.run([asm, str(td / "GString.aii"), "-o", str(td / "g.obj")],
                               capture_output=True, text=True)
            check("GString.lib assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[:200])
            ours = kinds((td / "g.obj").read_bytes()) if (td / "g.obj").is_file() else {}
            apple = kinds(lib.read_bytes())
            check("GSTRERRORCODE KIND equals Apple's GSOString.lib",
                  "GSTRERRORCODE" in apple and ours.get("GSTRERRORCODE") == apple["GSTRERRORCODE"],
                  f"ours {ours.get('GSTRERRORCODE')} Apple {apple.get('GSTRERRORCODE')}")
        else:
            print(f"  note: Apple's GString.lib / GSOString.lib not under {a.gsos_src}; synthetic checks only")
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
