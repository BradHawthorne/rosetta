#!/usr/bin/env python3
"""MPW AsmIIGS `-o DIR:` writes DIR:<source leaf>.obj.  GSOS61-75.

Eight GS/OS makefiles (NoteSynth, NoteSeq, the Apple and Card6850 MIDI drivers, Patch2, Patch3,
QuickerGraph, Patch Setup) assemble into an object folder with a directory rule:

        ObjDir  =   :obj:
        {ObjDir}    ƒ   {SrcDir}
        .aii.obj    ƒ   .aii
            ASMIIGS -o {ObjDir} {SrcDir}{Default}.aii

An MPW path ending in `:` names a directory, and AsmIIGS then writes the object into it under the
source's leaf name plus `.obj`.  mpwmake passed the folder to asmiigs as the output file
("Cannot write output file: obj").  A folder that does not exist in the copied tree (an empty
folder does not survive every archive) is created, as it is when the rule builds into it.

Checks:
  - `AsmIIGS -o :obj: a.aii` with `obj` present writes obj/a.aii.obj;
  - the same with no `obj` folder creates it and writes obj/a.aii.obj;
  - a directory rule `{ObjDir} ƒ {SrcDir}` / `.aii.obj ƒ .aii` builds `:obj:b.aii.obj`;
  - `-o x.obj` (a file) is unchanged.
"""
from __future__ import annotations

import argparse
import shutil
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
    with tempfile.TemporaryDirectory(prefix="mpwmake-odir-") as tmp:
        cwd = Path(tmp)
        for n in ("a.aii", "b.aii", "c.aii"):
            (cwd / n).write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "ObjDir\t=\t:obj:\n"
            "SrcDir\t=\t:\n"
            "{ObjDir}a.aii.obj ƒ a.aii\n    AsmIIGS -o :obj: a.aii\n"
            "{ObjDir}\tƒ\t{SrcDir}\n"
            ".aii.obj\tƒ\t.aii\n\tASMIIGS -o {ObjDir} {SrcDir}{Default}.aii\n"
            "{ObjDir}b.aii.obj\tƒ\t{SrcDir}b.aii\n"
            "c.obj ƒ c.aii\n    AsmIIGS -o c.obj c.aii\n", encoding="utf-8", newline="\n")

        def run(target: str) -> subprocess.CompletedProcess:
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        (cwd / "obj").mkdir()
        r = run(":obj:a.aii.obj")
        check("-o :obj: with obj present writes obj/a.aii.obj",
              r.returncode == 0 and (cwd / "obj" / "a.aii.obj").is_file(),
              (r.stderr + r.stdout).strip()[-160:])
        shutil.rmtree(cwd / "obj")
        r = run(":obj:a.aii.obj")
        check("-o :obj: with no obj folder creates it and writes obj/a.aii.obj",
              r.returncode == 0 and (cwd / "obj" / "a.aii.obj").is_file(),
              (r.stderr + r.stdout).strip()[-160:])
        r = run(":obj:b.aii.obj")
        check("directory rule builds :obj:b.aii.obj",
              r.returncode == 0 and (cwd / "obj" / "b.aii.obj").is_file(),
              (r.stderr + r.stdout).strip()[-160:])
        r = run("c.obj")
        check("-o c.obj (a file) is unchanged", r.returncode == 0 and (cwd / "c.obj").is_file(),
              (r.stderr + r.stdout).strip()[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
