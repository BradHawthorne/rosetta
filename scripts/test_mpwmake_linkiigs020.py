#!/usr/bin/env python3
"""`LinkIIgs020` is LinkIIGS.  Ledger GSOS61-104.

GSFirmware/AD3.5Driver/AD35Driver.make links with `LinkIIgs020`, a name no other makefile uses and
the archive does not document; mpwmake stopped with MISSING-TOOL.  The name reads as the 68020 build
of LinkIIGS, but until an oracle measured it mpwmake did not alias it.  Now one does: with LinkIIgs
in its place, AD35Driver builds 8,704 bytes byte-identical to Apple's ROM 4 "Mark Twain" dump at
$FF3400 (the $FF bank GSFirmware/BuildFFROM assembles, where AD35drvr.bin is overlaid at $3400).

Checks (a makefile `t ƒ t.obj` / `LinkIIgs020 t.obj -o t`, built and compared with `LinkIIgs`):
  * the make passes and writes t;
  * t is byte-identical to the same rule spelled `LinkIIgs`;
  * an unknown tool still stops with MISSING-TOOL.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\tMACHINE\tM65816\nmain\tPROC\n\tLONGA\tON\n\tlda\t#$1234\n\trtl\n\tENDP\n\tEND\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    outs = {}
    for tool in ("LinkIIgs020", "LinkIIgs", "LinkNowhere"):
        with tempfile.TemporaryDirectory(prefix="mpwmake-l020-") as tmp:
            cwd = Path(tmp)
            (cwd / "t.aii").write_text(SRC, encoding="ascii", newline="\n")
            make = f"t ƒ t.obj\n\t{tool} t.obj -o t\nt.obj ƒ t.aii\n\tAsmIIGS t.aii -o t.obj\n"
            (cwd / "Makefile").write_text(make, encoding="utf-8", newline="\n")
            r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                "--target", "t", "--root", str(cwd),
                                "--asmiigs", str(a.asmiigs.resolve()),
                                "--linkiigs", str(a.linkiigs.resolve())],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            out = cwd / "t"
            outs[tool] = (r.returncode, (r.stderr + r.stdout).strip(), out.read_bytes() if out.is_file() else None)
    rc, msg, data = outs["LinkIIgs020"]
    check("LinkIIgs020: make passes and writes t", rc == 0 and data is not None, msg[-200:])
    check("LinkIIgs020 output equals LinkIIgs output", data is not None and data == outs["LinkIIgs"][2])
    rc, msg, _ = outs["LinkNowhere"]
    check("an unknown tool still stops: MISSING-TOOL", rc != 0 and "MISSING-TOOL" in msg, msg[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
