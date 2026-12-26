#!/usr/bin/env python3
"""MPW Make matches a target name whatever its case.  GSOS61-73.

MPW runs on HFS, where file names are case-insensitive, and Make looks a
dependency up among the rules the same way.  GSToolbox/ControlMgr/makefile has
`Tool016` depend on `stattextproc.asm.obj` and `picproc.asm.obj`, built by the
rules `StatTextProc.asm.obj` and `PicProc.asm.obj`.  mpwmake matched exactly,
found no rule and no file, and stopped with "missing dependency
stattextproc.asm.obj".

Checks: `app.obj ƒ lower.obj` with a rule for `Lower.obj`, and a command-line
target in yet another case:
  - the dependency's rule runs and the build succeeds;
  - `--target LOWER.OBJ` builds the `Lower.obj` rule.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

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
    for target, label in (("app.obj", "a lowercase dependency runs the rule for Lower.obj"),
                          ("LOWER.OBJ", "--target LOWER.OBJ builds the rule for Lower.obj")):
        with tempfile.TemporaryDirectory(prefix="mpwmake-case-") as tmp:
            cwd = Path(tmp)
            (cwd / "Lower.aii").write_text(SRC, encoding="ascii", newline="\n")
            (cwd / "Makefile").write_text(
                "app.obj ƒ lower.obj\n\tDuplicate lower.obj app.obj\n\n"
                "Lower.obj ƒ Lower.aii\n\tAsmIIGS Lower.aii -o Lower.obj\n",
                encoding="utf-8", newline="\n")
            r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                "--target", target, "--root", str(cwd),
                                "--asmiigs", str(a.asmiigs.resolve()),
                                "--linkiigs", str(a.linkiigs.resolve())],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            out = r.stdout + r.stderr
            want = cwd / ("app.obj" if target == "app.obj" else "Lower.obj")
            check(label, r.returncode == 0 and want.is_file(), out.strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
