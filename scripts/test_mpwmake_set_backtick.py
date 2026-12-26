#!/usr/bin/env python3
"""MPW `Set` and backtick command substitution in a recipe.  Ledger GSOS61-82.

GSToolbox/TextEdit/MakeFile:74-78, the rule that assembles each of TextEdit's 19 sources:

    .aii.obj  ƒ  .aii
    		Set Echo 0
    		Set DebugSymbols 0
    		Echo "	AsmIIGS -d DebugSymbols=`if {DebugSymbols};echo '1';else;echo '0';end` ..."
    		AsmIIGS -d DebugSymbols=`if {DebugSymbols};echo '1';else;echo '0';end` -wi -unsafe ...

and its Tool034 rule echoes "# `date -t` ----- Linking object modules.".  mpwmake stopped at
the first `Set` (MISSING-TOOL), so the makefile never built and the shipped TOOL034 could not
be compared.  `Set NAME VALUE` sets a shell variable for the commands after it; a backtick
runs its commands and is replaced by what they echo.

Checks:
  - `Set Flag 1` then `-d Sym=`if {Flag};echo '1';else;echo '0';end`` assembles Sym=1, and
    `Set Flag 0` assembles Sym=0 (an unset Flag would read as false: the first case shows the
    Set took effect);
  - a later rule sees a variable set by an earlier one (one MPW shell runs the whole make);
  - `Echo "... `date -t` ..."` runs;
  - a backtick holding a command mpwmake does not run is refused, not passed through.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\nA START\n        DC.W $1230+Sym\n        END\n"
BT = "`if {Flag};echo '1';else;echo '0';end`"


def makefile(flag: str) -> str:
    return (
        "prog ƒ a.aii.obj b.aii.obj\n"
        "    Echo \"# `date -t` ----- Linking\"\n"
        "    linkiigs -o prog a.aii.obj\n"
        "a.aii.obj ƒ a.aii\n"
        "    Set Echo 0\n"
        f"    Set Flag {flag}\n"
        f"    Echo \"\tAsmIIGS -d Sym={BT} a.aii\"\n"
        f"    AsmIIGS -d Sym={BT} a.aii -o a.aii.obj\n"
        "b.aii.obj ƒ a.aii\n"
        f"    AsmIIGS -d Sym={BT} a.aii -o b.aii.obj\n"
    )


BAD = ("prog ƒ a.aii\n"
       "    AsmIIGS -d Sym=`Files -q` a.aii -o a.aii.obj\n")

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

    def make(cwd: Path) -> subprocess.CompletedProcess[str]:
        return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                               "--target", "prog", "--root", str(cwd),
                               "--asmiigs", str(a.asmiigs.resolve()),
                               "--linkiigs", str(a.linkiigs.resolve())],
                              cwd=cwd, capture_output=True, text=True, timeout=120)

    for flag, want in (("1", b"\x31\x12"), ("0", b"\x30\x12")):
        with tempfile.TemporaryDirectory(prefix="mpwmake-set-") as tmp:
            cwd = Path(tmp)
            (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
            (cwd / "Makefile").write_text(makefile(flag), encoding="utf-8", newline="\n")
            r = make(cwd)
            out = (r.stdout + r.stderr).strip()
            if r.returncode:
                check(f"Set Flag {flag}: the make runs", False, out[-200:])
                continue
            for obj, label in (("a.aii.obj", "the same rule"), ("b.aii.obj", "a later rule")):
                p = cwd / obj
                data = p.read_bytes() if p.exists() else b""
                check(f"Set Flag {flag}: {label} assembles Sym={flag}", want in data,
                      "missing" if not data else "")
            check(f"Set Flag {flag}: the date backtick echoes", "----- Linking" in out, out[-120:])
    with tempfile.TemporaryDirectory(prefix="mpwmake-set-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(BAD, encoding="utf-8", newline="\n")
        r = make(cwd)
        out = (r.stdout + r.stderr).strip()
        check("a backtick with an unsupported command is refused",
              r.returncode != 0 and "Files" in out, out[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
