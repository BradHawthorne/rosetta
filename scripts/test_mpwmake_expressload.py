#!/usr/bin/env python3
"""An MPW LinkIIGS step writes ExpressLoad unless the line says `-x`.  GSOS61-66.

MPW LinkIIGS writes an ExpressLoad file by default; `-x` turns that off.  Apple's
GSFirmware/Applesoft/Applesoft.make:11 (`LinkIIgs Applesoft.obj -o Applesoft.rel`) and
A.U.G/Installer/MakeFile (`linkIIGS -t $B3 -at $DB07 ...`) give files whose first
segment is ~ExpressLoad; NetworkCDEV's `linkiigs -x -lseg:$1000 network ...` gives
network.Load with no ~ExpressLoad.  linkiigs writes ExpressLoad only with `-E`, so
mpwmake's links never did.

Checks (segment names of the output):
  - `LinkIIGS a.aii.obj -o e.Load` -> ~ExpressLoad first, then the code segment;
  - `LinkIIGS -x a.aii.obj -o x.Load` -> no ~ExpressLoad;
  - both are load files: no symbol records (GSOS61-65) -- checked by the absence of
    $E6 in either file's segments' first records is left to mpwmake_link_load_file.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "         MACHINE 65816\nmain     PROC\n         LDA #1\n         RTL\n         ENDP\n         END\n"
MAKE = (
    "el ƒ a.aii.obj\n"
    "    LinkIIGS a.aii.obj -o e.Load\n"
    "nox ƒ a.aii.obj\n"
    "    LinkIIGS -x a.aii.obj -o x.Load\n"
    "a.aii.obj ƒ a.aii\n"
    "    AsmIIGS a.aii\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segs(path: Path) -> list[str]:
    d, out, pos = path.read_bytes(), [], 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        n = pos + dn + 10
        out.append(d[n + 1:n + 1 + d[n]].decode("latin-1"))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-el-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        for target, out, want_el in (("el", "e.Load", True), ("nox", "x.Load", False)):
            r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                "--target", target, "--root", str(cwd),
                                "--asmiigs", str(a.asmiigs.resolve()),
                                "--linkiigs", str(a.linkiigs.resolve())],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            msg = (r.stderr + r.stdout).strip()
            check(f"{target}: the link runs", r.returncode == 0 and (cwd / out).is_file(), msg[-200:])
            if not (cwd / out).is_file():
                continue
            names = segs(cwd / out)
            if want_el:
                check("  no -x: ~ExpressLoad first, then main", names == ["~ExpressLoad", "main"], names)
            else:
                check("  -x: no ~ExpressLoad", "~ExpressLoad" not in names and names == ["main"], names)
    if failures:
        print(f"\nFAIL: {len(failures)} check(s)")
        return 1
    print("\nOK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
