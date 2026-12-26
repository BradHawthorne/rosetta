#!/usr/bin/env python3
"""`Set NAME "`Directory`"` in a recipe holds the shell's folder.  GSOS61-98.

GS.OS/MakeFiles/make.as.fst builds equates.dump with
    Set YeOldeDirectory "`Directory`"
    Directory {ASFST}
    AsmIIGS -o :obj:equates.o :src:equates.aii {AsmOptions}
    Delete -i :obj:equates.o
    Directory "{YeOldeDirectory}"
GSOS61-61 runs a backtick `Directory` when its command runs, but a `Set` is
evaluated as the recipe is chosen (GSOS61-82), and that path passed no folder:
mpwmake refused the backtick and make.as.fst failed.  The recipe is chosen just
before it runs, so the folder is the one the shell is in then, before the
recipe's own Directory commands.

Checks (a recipe saves the folder, moves to :sub:, assembles a.aii there,
moves back, assembles b.aii):
  - the make succeeds;
  - sub:a.o is written in sub, and app in the starting folder.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\n{0}\t\tPROC\tEXPORT\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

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
    with tempfile.TemporaryDirectory(prefix="mpwmake-setdir-") as tmp:
        root = Path(tmp) / "Make"
        (root / "sub").mkdir(parents=True)
        (root / "sub" / "a.aii").write_text(SRC.format("a"), encoding="ascii", newline="\n")
        (root / "b.aii").write_text(SRC.format("b"), encoding="ascii", newline="\n")
        mk = ("app ƒ :sub:a.aii b.aii\n"
              "\tSet Old \"`Directory`\"\n"
              "\tDirectory :sub:\n"
              "\tasmIIGS a.aii -o a.o\n"
              "\tDirectory \"{Old}\"\n"
              "\tasmIIGS b.aii -o app\n")
        (root / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "app", "--root", str(root),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=root, capture_output=True, text=True, timeout=120)
        check("the make succeeds", r.returncode == 0, (r.stderr + r.stdout).strip()[-240:])
        check("a.o is written in sub", (root / "sub" / "a.o").is_file())
        check("app is written in the starting folder (Directory \"{Old}\" went back)",
              (root / "app").is_file() and not (root / "sub" / "app").exists())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
