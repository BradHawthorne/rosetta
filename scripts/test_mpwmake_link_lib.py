#!/usr/bin/env python3
"""MPW LinkIIGS `-lib FILE` searches a library: only the members the link needs are linked.  GSOS61-78.

A.U.G/Installer/MakeFile links `... -lib {Obj}GSOString.lib -o {Obj}Installer.Load`, where
GSOString.lib is the MakeLibIIGS library of GString.lib's eight routines (ADU, SlotsCDEV,
GSCalcNDA, SetStartCDEV, FolderPrivCDEV, LogonCDEV and Apple.Bowl use `-lib` too).  mpwmake passed
`-lib` through: linkiigs read it as `-l ib` ("Library not found: ib") and took the path as one
more object, so every member and the ~LIBDICT segment were linked.  Apple's Installer `main`
segment is 1690 bytes; the whole library made it 4445.

Checks, on a makefile that builds lib.lib (MakeLibIIGS of two routines, used and unused) and
links `-lib lib.lib` after an object that calls `used`:
  - the link succeeds, holds `used`'s bytes, and reports no "Library not found";
  - nothing of the library dictionary is linked: the code is the caller plus `used`, 9 bytes
    (since GSOS61-79 the library carries Apple's LIBDICT and linkiigs takes one segment);
  - `-lib` naming a library in a subfolder (`:libs:lib.lib`) works the same.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []

CALLER = "\t\tMACHINE\tM65816\nmain\t\tPROC\tEXPORT\n\t\tJSL\tused\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
LIB = ("\t\tMACHINE\tM65816\n"
       "used\t\tPROC\tEXPORT\n\t\tLDA\t#$1234\n\t\tRTL\n\t\tENDP\n"
       "unused\t\tPROC\tEXPORT\n\t\tLDA\t#$5678\n\t\tLDX\t#$9ABC\n\t\tRTL\n\t\tENDP\n\t\tEND\n")


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def code_lengths(d: bytes) -> list[int]:
    """LENGTH of each load segment that is not ~ExpressLoad (KIND low byte 1 with the dynamic bit)."""
    pos, out = 0, []
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        if struct.unpack_from("<H", d, pos + 0x14)[0] != 0x8001:
            out.append(struct.unpack_from("<I", d, pos + 8)[0])
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-lib-") as tmp:
        cwd = Path(tmp)
        (cwd / "libs").mkdir()
        (cwd / "c.aii").write_text(CALLER, encoding="ascii", newline="\n")
        (cwd / "l.aii").write_text(LIB, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "app ƒ c.aii.obj lib.lib\n"
            "\tlinkIIGS -t $B3 c.aii.obj -lib lib.lib -o app\n"
            "app2 ƒ c.aii.obj :libs:lib.lib\n"
            "\tlinkIIGS -t $B3 c.aii.obj -lib :libs:lib.lib -o app2\n"
            "c.aii.obj ƒ c.aii\n\tasmIIGS c.aii -o c.aii.obj\n"
            "l.aii.obj ƒ l.aii\n\tasmIIGS l.aii -o l.aii.obj\n"
            "lib.lib ƒ l.aii.obj\n\tmakelibIIGS -l lib.lib -r l.aii.obj\n"
            ":libs:lib.lib ƒ l.aii.obj\n\tmakelibIIGS -l :libs:lib.lib -r l.aii.obj\n",
            encoding="utf-8", newline="\n")

        def run(target: str) -> subprocess.CompletedProcess:
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        for target in ("app", "app2"):
            r = run(target)
            out = cwd / target
            data = out.read_bytes() if out.is_file() else b""
            msg = (r.stderr + r.stdout).strip()[-200:]
            check(f"{target}: links", r.returncode == 0 and bool(data), msg)
            check(f"{target}: holds used (LDA #$1234)", b"\xa9\x34\x12" in data, msg)
            check(f"{target}: the library is searched, not linked as an object",
                  "Library not found" not in r.stderr + r.stdout, msg)
            # caller 5 + used 4; no ~LIBDICT bytes, and (GSOS61-79: Apple's LIBDICT) only the
            # segment that defines `used`.
            check(f"{target}: no library dictionary is linked: code is 9 bytes",
                  code_lengths(data) == [9], f"{code_lengths(data)} {msg}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
