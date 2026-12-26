#!/usr/bin/env python3
"""MPW AsmIIGS `-unsafe`, `-wi` and `-w` change no output byte: mpwmake drops them.  GSOS61-71.

GSToolbox/TextEdit/*.aii: "All the files in GSTextEdit must be assembled with
the "-unsafe" option to pass unresolved references to the linker."  asmiigs
already does that: an undeclared symbol becomes an external reference, with a
warning.  `-wi` (always beside -unsafe) and `-w` only quiet warnings.  20
makefile lines use them (ControlMgr, QDAux, QD, StdFile, TextEdit, desk, ...),
and mpwmake refused each as an untranslated option.  Measured: Apple's
SYSTEM/TOOLS/TOOL023, whose makefile assembles with `-unsafe -w`, rebuilds
byte-identical from GSToolbox/StdFile without them (after LNK-34).

GSOS61-84.  `-t` too: Debugger/makefile's `AsmIIGS -t -d ThisIsRam=1 ...`.  Measured:
with -t dropped the make builds debug.init whose `main` memory image (60,677 bytes) is
identical to the Apple-built debug.init in the same folder.

Checks: a makefile step `AsmIIGS -t u.aii -unsafe -wi -w -o u.obj`, on a PROC that
calls an undeclared routine,
  - succeeds;
  - writes the same object as `asmiigs u.aii -o ref.obj`.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tJSL\tother\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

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
    with tempfile.TemporaryDirectory(prefix="mpwmake-unsafe-") as tmp:
        cwd = Path(tmp)
        (cwd / "u.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text("u.obj ƒ u.aii\n\tAsmIIGS -t u.aii -unsafe -wi -w -o u.obj\n",
                                      encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile", "--target", "u.obj",
                            "--root", str(cwd), "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        check("AsmIIGS -t -unsafe -wi -w: the step succeeds", r.returncode == 0 and (cwd / "u.obj").exists(),
              (r.stdout + r.stderr).strip()[-160:])
        subprocess.run([str(a.asmiigs), "u.aii", "-o", "ref.obj"], cwd=cwd, capture_output=True)
        same = (cwd / "u.obj").exists() and (cwd / "u.obj").read_bytes() == (cwd / "ref.obj").read_bytes()
        check("same object as asmiigs without the options", same)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
