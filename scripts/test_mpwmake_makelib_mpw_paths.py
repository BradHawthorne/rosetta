#!/usr/bin/env python3
"""MakeLibIIGS names each member file by its leaf, however the object is written.  GSOS61-97.

GS.OS/MakeFiles/make.MSDos builds

    MakeLibIIGS -l "{WorkFolder}"MSDos.lib -r "{object}"MSDos.Calls.obj "{Object}"MSDos.Subs.obj ...

with {Object} = `::Object:`.  mpwmake took a file's dictionary name as
`Path(name.replace(":", "/")).name`, and on Windows `//Object/MSDos.Calls.obj` is a UNC share
whose `.name` is empty, so every source-file entry of the LIBDICT had an empty name and
linkiigs refused the library ("LIBDICT source-file entry is invalid").  GSOS61-79's oracle,
GSOString.lib, names its object with no leading colons, so it never met this.

Checks (a library of `used` built from `::Obj:l.aii.obj`, `:Obj2:m.aii.obj` and a plain name,
linked after a caller):
  - the LIBDICT files are L.AII.OBJ, M.AII.OBJ, N.AII.OBJ, in order;
  - the app links, and only `used` is taken (code 9 bytes).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CALLER = "\t\tMACHINE\tM65816\nmain\t\tPROC\tEXPORT\n\t\tJSL\tused\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
LIB_L = "\t\tMACHINE\tM65816\nused\t\tPROC\tEXPORT\n\t\tLDA\t#$1234\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
LIB_M = "\t\tMACHINE\tM65816\nother\t\tPROC\tEXPORT\n\t\tLDA\t#$5678\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
LIB_N = "\t\tMACHINE\tM65816\nthird\t\tPROC\tEXPORT\n\t\tLDX\t#$9ABC\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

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


def dict_files(lib: bytes) -> list[str]:
    if not lib:
        return []
    p = struct.unpack_from("<H", lib, 0x2A)[0]
    n = struct.unpack_from("<I", lib, p + 1)[0]
    t0, q, out = lib[p + 5:p + 5 + n], 0, []
    while q + 3 <= len(t0):
        k = t0[q + 2]
        out.append(t0[q + 3:q + 3 + k].decode("latin-1"))
        q += 3 + k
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
    with tempfile.TemporaryDirectory(prefix="mpwmake-libpaths-") as tmp:
        top = Path(tmp)
        root = top / "Make"
        for d in (root, top / "Obj", root / "Obj2"):
            d.mkdir(parents=True, exist_ok=True)
        for name, src in (("c", CALLER), ("l", LIB_L), ("m", LIB_M), ("n", LIB_N)):
            (root / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
        mk = ("app ƒ c.aii.obj lib.lib\n\tlinkIIGS -t $B3 c.aii.obj -lib lib.lib -o app\n"
              "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
              "::Obj:l.aii.obj ƒ l.aii\n\tasmIIGS l.aii -o ::Obj:l.aii.obj\n"
              ":Obj2:m.aii.obj ƒ m.aii\n\tasmIIGS m.aii -o :Obj2:m.aii.obj\n"
              "n.aii.obj ƒ n.aii\n\tasmIIGS n.aii -o n.aii.obj\n"
              "lib.lib ƒ ::Obj:l.aii.obj :Obj2:m.aii.obj n.aii.obj\n"
              "\tmakelibIIGS -l lib.lib -r ::Obj:l.aii.obj :Obj2:m.aii.obj n.aii.obj\n")
        (root / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "app", "--root", str(root),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=root, capture_output=True, text=True, timeout=120)
        msg = (r.stderr + r.stdout).strip()[-240:]
        lib = (root / "lib.lib").read_bytes() if (root / "lib.lib").is_file() else b""
        files = dict_files(lib)
        check("LIBDICT files are L.AII.OBJ, M.AII.OBJ, N.AII.OBJ",
              files == ["L.AII.OBJ", "M.AII.OBJ", "N.AII.OBJ"], f"{files} {msg}")
        data = (root / "app").read_bytes() if (root / "app").is_file() else b""
        check("the app links and takes only `used`: code 9 bytes",
              r.returncode == 0 and code_lengths(data) == [9], f"{code_lengths(data)} {msg}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
