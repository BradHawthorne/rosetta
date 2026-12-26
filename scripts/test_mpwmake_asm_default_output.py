#!/usr/bin/env python3
"""AsmIIGS with no -o writes <source>.obj.  GSOS61-54.

The GS/OS makefiles name an assembly's object `<source>.obj` and build it
with a bare `AsmIIGS <source>`: 235 rules in 74 makefiles, e.g. NetBoot
ATInit `atinit.aii.obj ƒ atinit.aii` / `asmiigs atinit.aii`.  mpwmake ran
asmiigs with no output name, asmiigs wrote `atinit.omf`, and the link
step read a file that did not exist ("Cannot read input file:
atinit.aii.obj").

Checks:
  - a bare `asmiigs a.aii` makes `a.aii.obj`, and the link that names it
    succeeds;
  - a source in a subdirectory (`:sub:b.aii`) gets its object beside it;
  - an explicit `-o` is still the output.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\n{name} START\n        RTL\n        END\n"
MAKE = (
    "prog ƒ a.aii.obj :sub:b.aii.obj c.o\n"
    "    linkiigs -o prog a.aii.obj :sub:b.aii.obj c.o\n"
    "a.aii.obj ƒ a.aii\n"
    "    asmiigs a.aii\n"
    ":sub:b.aii.obj ƒ :sub:b.aii\n"
    "    asmiigs :sub:b.aii\n"
    "c.o ƒ c.aii\n"
    "    asmiigs -o c.o c.aii\n"
)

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
    with tempfile.TemporaryDirectory(prefix="mpwmake-obj-") as tmp:
        cwd = Path(tmp)
        (cwd / "sub").mkdir()
        (cwd / "a.aii").write_text(SRC.format(name="A"), encoding="ascii", newline="\n")
        (cwd / "sub" / "b.aii").write_text(SRC.format(name="B"), encoding="ascii", newline="\n")
        (cwd / "c.aii").write_text(SRC.format(name="C"), encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "prog", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        check("mpwmake builds the target", r.returncode == 0, (r.stderr or r.stdout).strip()[-300:])
        check("bare asmiigs a.aii writes a.aii.obj", (cwd / "a.aii.obj").is_file())
        check("no stray a.omf", not (cwd / "a.omf").exists())
        check(":sub:b.aii's object is beside it", (cwd / "sub" / "b.aii.obj").is_file())
        check("explicit -o is still the output", (cwd / "c.o").is_file() and not (cwd / "c.aii.obj").exists())
        check("the link output exists", (cwd / "prog").is_file())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
