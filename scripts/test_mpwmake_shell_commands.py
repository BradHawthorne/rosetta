#!/usr/bin/env python3
"""mpwmake runs the MPW shell's Directory, Delete and Rename.  GSOS61-76.

Eleven GS/OS makefiles stopped at "MISSING-TOOL directory/delete/rename".  Patch2 builds the tool
locator's objects in their own folder:

    :::tl:loading.asm.obj    ƒ   :::tl:loading.asm
        directory :::tl
        asmiigs loading.asm
        directory ::patch:patch2

MPW Make resolves targets and dependencies against the makefile's folder and writes a script; the
shell runs it, so `Directory` moves the current folder for the commands that follow, until the next
`Directory`.  `Delete [-i] [-y] FILE...` removes files (`-i`: a missing file is not an error);
`Rename [-y] OLD NEW` renames (`-y`: replace NEW).

Checks:
  - `directory :sub` then `asmiigs a.aii` assembles sub/a.aii into sub/a.aii.obj, and a later
    `directory ::` returns: the next command's relative path is the makefile's folder again;
  - the dependency `:sub:a.aii` is found from the makefile's folder whatever the current folder;
  - `Delete -i gone x.tmp` removes x.tmp and ignores the missing file; `Delete gone` fails;
  - `Rename -y a.tmp b.tmp` replaces b.tmp; `Rename a.tmp b.tmp` fails when b.tmp exists.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []
SRC = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n"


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
    with tempfile.TemporaryDirectory(prefix="mpwmake-shell-") as tmp:
        cwd = Path(tmp)
        (cwd / "sub").mkdir()
        (cwd / "sub" / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            ":sub:a.aii.obj ƒ :sub:a.aii\n"
            "    directory :sub\n"
            "    asmiigs a.aii\n"
            "    directory ::\n"
            "    echo here > back.txt\n"
            "del ƒ\n    Delete -i gone x.tmp\n"
            "delstrict ƒ\n    Delete gone\n"
            "ren ƒ\n    Rename -y a.tmp b.tmp\n"
            "renstrict ƒ\n    Rename c.tmp d.tmp\n", encoding="utf-8", newline="\n")

        def run(target: str) -> subprocess.CompletedProcess:
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        r = run(":sub:a.aii.obj")
        msg = (r.stderr + r.stdout).strip()[-160:]
        check("directory :sub / asmiigs a.aii writes sub/a.aii.obj",
              r.returncode == 0 and (cwd / "sub" / "a.aii.obj").is_file(), msg)
        check("directory :: returns: echo > back.txt lands in the makefile's folder",
              (cwd / "back.txt").is_file() and not (cwd / "sub" / "back.txt").exists(), msg)

        (cwd / "x.tmp").write_text("x")
        r = run("del")
        check("Delete -i gone x.tmp removes x.tmp, ignores the missing file",
              r.returncode == 0 and not (cwd / "x.tmp").exists(), (r.stderr + r.stdout).strip()[-160:])
        r = run("delstrict")
        check("Delete gone (no -i) fails", r.returncode != 0 and "MISSING-TOOL" not in r.stdout + r.stderr,
              (r.stderr + r.stdout).strip()[-160:])

        (cwd / "a.tmp").write_text("new")
        (cwd / "b.tmp").write_text("old")
        r = run("ren")
        check("Rename -y a.tmp b.tmp replaces b.tmp",
              r.returncode == 0 and not (cwd / "a.tmp").exists()
              and (cwd / "b.tmp").read_text() == "new", (r.stderr + r.stdout).strip()[-160:])
        (cwd / "c.tmp").write_text("c")
        (cwd / "d.tmp").write_text("d")
        r = run("renstrict")
        check("Rename c.tmp d.tmp (no -y) fails when d.tmp exists",
              r.returncode != 0 and "MISSING-TOOL" not in r.stdout + r.stderr
              and (cwd / "d.tmp").read_text() == "d", (r.stderr + r.stdout).strip()[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
