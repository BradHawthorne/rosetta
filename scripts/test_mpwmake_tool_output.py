#!/usr/bin/env python3
"""A tool step succeeds only when it wrote its output; MPW options are never
passed through untranslated.  GSOS61-62.

GSFirmware/Applesoft/Applesoft.make assembles with
`AsmIIgs {userAOptions} -h Applesoft.aii -wt -o Applesoft.obj`.  mpwmake passed
`-h` through, asmiigs read it as --help, printed usage and exited 0 without
writing an object.  The link then read the Applesoft.obj already in the tree
(Apple's own), and the make sweep counted the row as PASS.  Separately,
`-define seconds=1` (GSToolbox/Sys.Resources time.date.ctl) was read as `-d efine`
followed by a source file named `seconds=1`.

Checks:
  - an MPW option with no translation (`-sym`; it was `-h` until GSOS61-67, `-unsafe` until GSOS61-71
    and `-f` until GSOS61-92 measured those) is refused as an unknown option,
    the stale object is left untouched and the link does not run;
  - a step that exits 0 without writing its `-o` file fails (`--help`, passed
    through as a Rosetta option, writes nothing);
  - `-define NAME=VALUE` defines NAME (the object holds 07 00, no FLAG reference);
  - the plain line builds, and the link output exists.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\nA START\n        DC.W FLAG\n        END\n"
STALE = b"stale object, not OMF"
MAKE = (
    "mpwflag ƒ\n"
    "    AsmIIGS -sym on a.aii -o a.obj\n"
    "    LinkIIGS -o prog a.obj\n"
    "nowrite ƒ\n"
    "    AsmIIGS --help -o a.obj\n"
    "    LinkIIGS -o prog a.obj\n"
    "good ƒ\n"
    "    AsmIIGS a.aii -define FLAG=7 -o a.obj\n"
    "    LinkIIGS -o prog a.obj\n"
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
    with tempfile.TemporaryDirectory(prefix="mpwmake-out-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")

        def run(target: str):
            (cwd / "a.obj").write_bytes(STALE)
            (cwd / "prog").unlink(missing_ok=True)
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        r = run("mpwflag")
        msg = (r.stderr + r.stdout).strip()
        check("an untranslated MPW option is refused", r.returncode != 0 and "unknown option -sym" in msg, msg[-200:])
        check("  the stale object is untouched", (cwd / "a.obj").read_bytes() == STALE)
        check("  the link does not run", not (cwd / "prog").exists())

        r = run("nowrite")
        msg = (r.stderr + r.stdout).strip()
        check("a step that writes no -o output fails",
              r.returncode != 0 and "did not write" in msg, msg[-200:])
        check("  the link does not run", not (cwd / "prog").exists())

        r = run("good")
        msg = (r.stderr + r.stdout).strip()
        check("the plain line builds", r.returncode == 0, msg[-200:])
        data = (cwd / "a.obj").read_bytes()
        check("-define FLAG=7 defines FLAG", data != STALE and b"\x07\x00" in data and b"FLAG" not in data)
        check("the link output exists", (cwd / "prog").is_file())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
