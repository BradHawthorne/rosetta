#!/usr/bin/env python3
"""An undefined MPW variable in a command expands to nothing.  GSOS61-58.

MPW substitutes the null string for a variable that is not set.  The
GS/OS makefiles rely on it for option variables a user's startup may
set and usually does not: `{AsmOptions}` (30 makefiles), `{LnkOptions}`
(31), `{AutoDuplicate}` (29), and in GS.OS/Drivers/ATRam and
SetupFiles/ATResponder `asmiigs {aiigsoptions} -o {Default}.oii
{Default}.aii`, where `aiigsoptions` is defined nowhere.  mpwmake left
`{aiigsoptions}` in the command, and asmiigs took it for the input file:
"{aiigsoptions}: Cannot open input file".

Checks:
  - `asmiigs {aiigsoptions} -o {Default}.oii {Default}.aii` in a suffix
    rule assembles a.aii (the built-ins still expand);
  - `linkiigs {LnkOptions} -o prog a.oii` links;
  - a defined variable still expands (`{Opts}` = `-d FLAG=5` reaches the
    assembler);
  - `--var` still counts as defined.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\nA START\n        DC.W FLAG\n        END\n"
MAKE = (
    "Opts = -d FLAG=5\n"
    "prog ƒ a.oii\n"
    "    linkiigs {LnkOptions} -o prog a.oii\n"
    ".oii ƒ .aii\n"
    "    asmiigs {aiigsoptions} {Opts} {Extra} -o {Default}.oii {Default}.aii\n"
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

    def make(cwd: Path, extra: list[str]) -> subprocess.CompletedProcess[str]:
        return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                               "--target", "prog", "--root", str(cwd),
                               "--asmiigs", str(a.asmiigs.resolve()),
                               "--linkiigs", str(a.linkiigs.resolve()), *extra],
                              cwd=cwd, capture_output=True, text=True, timeout=120)

    with tempfile.TemporaryDirectory(prefix="mpwmake-undef-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = make(cwd, [])
        check("undefined {aiigsoptions}/{Extra}/{LnkOptions} expand to nothing", r.returncode == 0,
              (r.stderr or r.stdout).strip()[-300:])
        obj = cwd / "a.oii"
        check("{Default} still expands: a.oii built", obj.is_file())
        check("a defined {Opts} still expands: FLAG=5",
              obj.is_file() and b"\x05\x00" in obj.read_bytes() and b"FLAG" not in obj.read_bytes())
        check("the link output exists", (cwd / "prog").is_file())

        for f in ("a.oii", "prog"):
            (cwd / f).unlink(missing_ok=True)
        r = make(cwd, ["--var", "Extra=-d OTHER=1"])
        check("--var still defines {Extra}", r.returncode == 0 and (cwd / "a.oii").is_file(),
              (r.stderr or r.stdout).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
