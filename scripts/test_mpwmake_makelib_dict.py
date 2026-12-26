#!/usr/bin/env python3
"""MakeLibIIGS writes Apple's library dictionary, so the linker takes only the segments it needs.  GSOS61-79.

A.U.G/Installer/MakeFile builds GSOString.lib with `makelibIIGS -l {Obj}GSOString.lib -r
{Obj}GString.lib.obj` and links it with `-lib`.  The tree keeps Apple's own build of it
(A.U.G/Installer/Objects/GSOString.lib).  Its ~LIBDICT holds three LCONST tables:
  - the files (number 1, `GSTRING.LIB.OBJ`);
  - one 12-byte entry per GLOBAL: name offset, file number, private flag, and the file offset
    of the segment that defines it;
  - the names, uppercase.
The header has LENGTH 0, load name `XXXXXXXXXX` and an empty segment name, and the member
segments are numbered from 2.  mpwmake wrote a Rosetta-only layout (name, file and segment
numbers) that linkiigs can read only as "pull the whole member" (LNK-04).  With Apple's form
linkiigs takes the one segment per symbol.  Apple's Installer `main` holds 1690 bytes of
GSOString; the whole library is 4445.

Checks:
  - a library of `used` and `unused` (two PROCs in one object) linked after a caller of
    `used`: the code is 9 bytes (caller 5 + used 4), and `unused`'s bytes are absent;
  - Apple's oracle: the member segments of Apple's GSOString.lib, written back as one object
    (segments numbered from 1) and put through makelibIIGS, give Apple's GSOString.lib byte
    for byte (skipped if the archive tree is absent).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ORACLE = ROOT / "external" / "GSOS_6.0.1_source" / "A.U.G" / "Installer" / "Objects" / "GSOString.lib"

CALLER = "\t\tMACHINE\tM65816\nmain\t\tPROC\tEXPORT\n\t\tJSL\tused\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
LIB = ("\t\tMACHINE\tM65816\n"
       "used\t\tPROC\tEXPORT\n\t\tLDA\t#$1234\n\t\tRTL\n\t\tENDP\n"
       "unused\t\tPROC\tEXPORT\n\t\tLDA\t#$5678\n\t\tLDX\t#$9ABC\n\t\tRTL\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(d: bytes):
    pos, out = 0, []
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        out.append((pos, bc))
        pos += bc
    return out


def code_lengths(d: bytes) -> list[int]:
    return [struct.unpack_from("<I", d, p + 8)[0] for p, _ in segments(d)
            if struct.unpack_from("<H", d, p + 0x14)[0] != 0x8001]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-dict-") as tmp:
        cwd = Path(tmp)
        (cwd / "c.aii").write_text(CALLER, encoding="ascii", newline="\n")
        (cwd / "l.aii").write_text(LIB, encoding="ascii", newline="\n")
        mk = ("app ƒ c.aii.obj lib.lib\n\tlinkIIGS -t $B3 c.aii.obj -lib lib.lib -o app\n"
              "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
              "l.aii.obj ƒ l.aii\n\tasmIIGS l.aii -o l.aii.obj\n"
              "lib.lib ƒ l.aii.obj\n\tmakelibIIGS -l lib.lib -r l.aii.obj\n"
              "apple.lib ƒ GString.lib.obj\n\tmakelibIIGS -l apple.lib -r GString.lib.obj\n")
        (cwd / "Makefile").write_text(mk, encoding="utf-8", newline="\n")

        def run(target: str) -> subprocess.CompletedProcess:
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        r = run("app")
        data = (cwd / "app").read_bytes() if (cwd / "app").is_file() else b""
        msg = (r.stderr + r.stdout).strip()[-200:]
        check("only the needed segment is linked: code is 9 bytes (caller 5 + used 4)",
              r.returncode == 0 and code_lengths(data) == [9], f"{code_lengths(data)} {msg}")
        check("unused (LDA #$5678) is not linked", data and b"\xa9\x78\x56" not in data, msg)

        if not ORACLE.is_file():
            print("  SKIP  Apple's GSOString.lib oracle (archive tree absent)")
        else:
            lib = ORACLE.read_bytes()
            obj = bytearray()
            for n, (pos, bc) in enumerate(segments(lib)[1:], 1):
                seg = bytearray(lib[pos:pos + bc])
                struct.pack_into("<H", seg, 0x22, n)
                obj += seg
            (cwd / "GString.lib.obj").write_bytes(bytes(obj))
            r = run("apple.lib")
            got = (cwd / "apple.lib").read_bytes() if (cwd / "apple.lib").is_file() else b""
            first = next((i for i in range(min(len(got), len(lib))) if got[i] != lib[i]),
                         None if len(got) == len(lib) else min(len(got), len(lib)))
            check("Apple's GSOString.lib rebuilt from its members is byte-identical",
                  got == lib, f"{len(got)} vs {len(lib)} bytes, first difference at {first} "
                              f"{(r.stderr + r.stdout).strip()[-160:]}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
