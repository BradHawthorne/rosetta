#!/usr/bin/env python3
"""mpwmake --vars-script runs an MPW variables script before the make.  GSOS61-93.

The GS/OS makefiles (GS.OS/MakeFiles/make.RAM5, make.SCSImanager, ...) name every
input through shell variables: `"{Drivers}"RAM5:RAM5.aii`, `-i "{common}"`,
`"{SDdrivers}"RAM5`.  Apple defines them in GS.OS/Scripts/GSOSvariables
("The following variables are required by the GS/OS makefiles..."):

    set Drivers     {GSOS}Drivers:      ;export Drivers
    set Common      {GSOS}Common:       ;export Common
    set SDsystem    {SystemDisk}System: ;export SDsystem
    set SDdrivers   {SDSystem}Drivers:  ;export SDdrivers

each relative to `{GSOS}`, and later ones built from earlier ones (with the case
of a name varying between definition and use).  mpwmake knew only --var.

Checks: with `--var GSOS=::` and a script of that shape (a comment line,
`;export`, a value built from an earlier variable, a name used in another
case), a makefile in Top/Make builds `"{Obj}"a.obj` from `"{Src}"a.aii`, where
both folders are siblings of Make; the object equals plain asmiigs's.  A
makefile assignment of the same name still overrides the script, and a
`--target` named through a variable is expanded first, as the MPW shell does.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tLDA\t#1\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
VARS = ("#\n# variables the makefiles need\n#\n\n"
        "set Base\t\t{GSOS}\t\t;export Base\n"
        "set Src\t\t{BASE}Src:\t\t;export Src\n"
        "set Obj\t\t{Base}Obj:\t\t;export Obj\n")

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
    with tempfile.TemporaryDirectory(prefix="mpwmake-vars-") as tmp:
        top = Path(tmp) / "Top"
        for d in ("Make", "Src", "Obj", "Scripts"):
            (top / d).mkdir(parents=True)
        (top / "Src" / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (top / "Scripts" / "vars").write_text(VARS, encoding="ascii", newline="\r")
        mk = top / "Make" / "Makefile"
        mk.write_text('"{Obj}"a.obj ƒ "{Src}"a.aii\n\tAsmIIGS "{Src}"a.aii -o "{Obj}"a.obj\n',
                      encoding="utf-8", newline="\n")

        def run(makefile: Path, target: str = "::Obj:a.obj") -> subprocess.CompletedProcess:
            # the rule's target, as the makefile names it once the variables expand
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", str(makefile),
                                   "--target", target, "--root", str(top / "Make"),
                                   "--asmiigs", str(a.asmiigs.resolve()), "--linkiigs", str(a.linkiigs.resolve()),
                                   "--var", "GSOS=::", "--vars-script", str(top / "Scripts" / "vars")],
                                  cwd=top / "Make", capture_output=True, text=True, timeout=120)

        r = run(mk)
        out = top / "Obj" / "a.obj"
        check("the variables script names the sibling folders", r.returncode == 0 and out.exists(),
              (r.stdout + r.stderr).strip()[-200:])
        subprocess.run([str(a.asmiigs), str(top / "Src" / "a.aii"), "-o", str(top / "ref.obj")], capture_output=True)
        check("same object as plain asmiigs", out.exists() and out.read_bytes() == (top / "ref.obj").read_bytes())

        out.unlink(missing_ok=True)
        r = run(mk, '"{Obj}"a.obj')   # as the shell would pass `make "{Obj}"a.obj`, expanded
        check("a target named through a variable", r.returncode == 0 and out.exists(),
              (r.stdout + r.stderr).strip()[-200:])

        (top / "Alt").mkdir()
        mk2 = top / "Make" / "Makefile2"
        mk2.write_text('Obj = ::Alt:\n"{Obj}"a.obj ƒ "{Src}"a.aii\n\tAsmIIGS "{Src}"a.aii -o "{Obj}"a.obj\n',
                       encoding="utf-8", newline="\n")
        r = run(mk2, "::Alt:a.obj")
        check("a makefile assignment overrides the script", r.returncode == 0 and (top / "Alt" / "a.obj").exists(),
              (r.stdout + r.stderr).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
