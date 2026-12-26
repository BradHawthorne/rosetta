#!/usr/bin/env python3
"""{AIIGSIncludes}: a shell variable from the environment, and AsmIIGS's
default include directory.  GSOS61-56.

The GS/OS sources include `all.macros` with no path (218 of them) and the
makefiles name `"{AIIGSIncludes}all.macros"` (GSToolbox/StdFile,
GSToolbox/TextEdit), which `SD.ODDS.N.Ends/All.Macros.Make` builds by
catenating `"{AIIGSIncludes}"M16.ACE ...`.  `{AIIGSIncludes}` is not set by
any makefile: it is an MPW shell variable naming the APW macro directory,
and AsmIIGS searches it after its `-i` directories.  mpwmake had no way to
set a shell variable and passed asmiigs no such directory, so every one of
those sources stopped at "Cannot include file: all.macros".

Checks, on All.Macros.Make's shape:
  - `--var AIIGSIncludes=<dir>` defines `{AIIGSIncludes}` (the Catenate
    rule writes `<dir>/All.Macros` from `"{AIIGSIncludes}"M16.A ...`);
  - a bare `asmiigs a.aii` whose source says `INCLUDE 'All.Macros'` finds
    it there, and the macro it defines assembles (a.aii.obj holds 42 99);
  - an explicit `-i` directory is searched before `{AIIGSIncludes}`;
  - a makefile assignment overrides a `--var` of the same name.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

M16A = "        MACRO\n&lab    MyMac\n&lab    DC.B $42\n        MEND\n"
M16B = "        MACRO\n&lab    Other\n&lab    DC.B $99\n        MEND\n"
SRC_A = ("        MACHINE 65816\n        INCLUDE 'All.Macros'\n"
         "A START\n        MyMac\n        Other\n        END\n")
# local/Pick.Macros shadows the {AIIGSIncludes} copy: $77, not $11.
SRC_B = ("        MACHINE 65816\n        INCLUDE 'Pick.Macros'\n"
         "B START\n        Pick\n        END\n")
PICK = "        MACRO\n&lab    Pick\n&lab    DC.B ${:02X}\n        MEND\n"
MAKE = (
    "MacroFiles = \"{AIIGSIncludes}\"M16.A ∂\n"
    "             \"{AIIGSIncludes}\"M16.B\n"
    "Unused = from-the-makefile\n"
    "prog ƒ a.aii.obj b.aii.obj\n"
    "    linkiigs -o prog a.aii.obj b.aii.obj\n"
    "a.aii.obj ƒ a.aii \"{AIIGSIncludes}All.Macros\"\n"
    "    asmiigs a.aii\n"
    "b.aii.obj ƒ b.aii\n"
    "    asmiigs -i :local: b.aii\n"
    "\"{AIIGSIncludes}All.Macros\" ƒ {MacroFiles}\n"
    "    Catenate {MacroFiles} >\"{AIIGSIncludes}All.Macros\"\n"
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
    with tempfile.TemporaryDirectory(prefix="mpwmake-aiigs-") as tmp:
        cwd = Path(tmp) / "w"
        inc = Path(tmp) / "AIIGSIncludes"
        cwd.mkdir()
        inc.mkdir()
        (cwd / "local").mkdir()
        (inc / "M16.A").write_text(M16A, encoding="ascii", newline="\n")
        (inc / "M16.B").write_text(M16B, encoding="ascii", newline="\n")
        (inc / "Pick.Macros").write_text(PICK.format(0x11), encoding="ascii", newline="\n")
        (cwd / "local" / "Pick.Macros").write_text(PICK.format(0x77), encoding="ascii", newline="\n")
        (cwd / "a.aii").write_text(SRC_A, encoding="ascii", newline="\n")
        (cwd / "b.aii").write_text(SRC_B, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "prog", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve()),
                            "--var", "AIIGSIncludes=" + str(inc) + "/",
                            "--var", "Unused=from-the-command-line"],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        check("mpwmake builds the target", r.returncode == 0, (r.stderr or r.stdout).strip()[-300:])
        check("--var defines {AIIGSIncludes}: All.Macros catenated there",
              (inc / "All.Macros").is_file())
        obj = cwd / "a.aii.obj"
        check("INCLUDE 'All.Macros' found through {AIIGSIncludes}",
              obj.is_file() and b"\x42\x99" in obj.read_bytes())
        objb = cwd / "b.aii.obj"
        check("-i is searched before {AIIGSIncludes}",
              objb.is_file() and b"\x77" in objb.read_bytes() and b"\x11" not in objb.read_bytes()[-64:])
        check("the link output exists", (cwd / "prog").is_file())

        dry = subprocess.run([sys.executable, "-c",
                              "import sys; sys.path.insert(0, sys.argv[1]); import mpwmake as m; "
                              "mf = m.Makefile(); mf.variables.update({'unused': 'cli'}); "
                              "mf.parse('Unused = mk\\n'); print(mf.variables['unused'])",
                              str(a.mpwmake.resolve().parent)],
                             capture_output=True, text=True, timeout=60)
        check("a makefile assignment overrides a --var", dry.stdout.strip() == "mk",
              (dry.stdout + dry.stderr).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
