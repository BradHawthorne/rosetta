#!/usr/bin/env python3
"""A default rule with dependencies after its source suffix.  GSOS61-89.

A.U.G/Finder/Finder.make builds every object with

    {ObjDir} ƒ {SrcDir}
    .obj ƒ .aii DP.equ Finder.equ IconObj.equ WindowBlk.equ
        AsmIIGS {AOPTIONS} -o {ObjDir}{Default}.obj {SrcDir}{Default}.aii

The default rule names the source suffix and then the files every object also
depends on.  mpwmake took a suffix rule only when the right side was one
suffix, so this line became an ordinary rule for a file named `.obj`, and
`:Objects:Request.obj` (no line of its own) failed with "missing dependency".

Checks:
  - an object with no line of its own is built by the default rule, through
    the directory rule;
  - an object with a dependency-only line is built the same way;
  - the extra dependencies count: a missing one is an error naming it;
  - a plain one-suffix default rule is unchanged (covered by mpwmake_rule_merge).
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\n{n} START\n        RTL\n        END\n"
MAKE = (
    "SrcDir = ':'\n"
    "ObjDir = ':Objects:'\n"
    "all ƒ {ObjDir}Request.obj {ObjDir}Main.obj\n"
    "{ObjDir} ƒ {SrcDir}\n"
    "{ObjDir}main.obj ƒ {SrcDir}Resource.equ\n"
    ".obj ƒ .aii DP.equ Finder.equ\n"
    "    asmiigs -o {ObjDir}{Default}.obj {SrcDir}{Default}.aii\n"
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

    def make(cwd: Path, target: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                               "--target", target, "--root", str(cwd),
                               "--asmiigs", str(a.asmiigs.resolve()),
                               "--linkiigs", str(a.linkiigs.resolve())],
                              cwd=cwd, capture_output=True, text=True, timeout=120)

    with tempfile.TemporaryDirectory(prefix="mpwmake-sfx-") as tmp:
        cwd = Path(tmp)
        (cwd / "Objects").mkdir()
        for n in ("Request", "Main"):
            (cwd / f"{n}.aii").write_text(SRC.format(n=n.upper()), encoding="ascii", newline="\n")
        for n in ("DP.equ", "Finder.equ", "Resource.equ"):
            (cwd / n).write_text("; equates\n", encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = make(cwd, "all")
        out = (r.stderr or r.stdout).strip()[-300:]
        check("make all succeeds", r.returncode == 0, out)
        check("Request.obj (no line of its own) built by `.obj f .aii DP.equ Finder.equ`",
              (cwd / "Objects" / "Request.obj").is_file(), out)
        # The dependency-only line spells the target 'main.obj', while 'all'
        # asks for 'Main.obj'.  HFS treats the two as one file, and mpwmake
        # builds it under the rule's spelling, so compare without case: an
        # exact 'Main.obj' check failed on case-sensitive hosts (Linux CI).
        objects = cwd / "Objects"
        check("Main.obj (dependency-only line) built by the same rule",
              objects.is_dir() and any(f.name.lower() == "main.obj"
                                       for f in objects.iterdir()), out)

        (cwd / "Finder.equ").unlink()
        (cwd / "Objects" / "Request.obj").unlink(missing_ok=True)
        r = make(cwd, ":Objects:Request.obj")
        check("a missing extra dependency of the default rule is an error naming it",
              r.returncode != 0 and "Finder.equ" in (r.stderr + r.stdout), (r.stderr or r.stdout).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
