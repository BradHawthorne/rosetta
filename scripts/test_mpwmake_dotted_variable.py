#!/usr/bin/env python3
"""An MPW shell variable name may hold `.` and `( )`.  Ledger GSOS61-100.

GS.OS/Scripts/GSOSvariables says `set SCSI.Manager(1meg)
{SupervisoryDrivers}SCSI.Manager(1meg):` and `set DOS3.3 {FSTs}DOS3.3:`, and
make.SCSImanager / Make.DOS3.3.FST name their sources `{SCSI.Manager(1meg)}
SCSIM.Header` and `{DOS3.3}...`.  mpwmake's names were letters, digits and
`_`, so the Set was not taken and the brace stayed literal: "missing
dependency {SCSI.Manager(1meg)}SCSIM.Header".

Checks (a --vars-script that sets `Src.Dir(1meg)` and `V.2`):
  - a rule whose dependency and command use `{Src.Dir(1meg)}a.aii` builds;
  - `{V.2}` in a command expands (the output is named by it);
  - `{Default}.aii`, a brace name then a dot outside it, is still the built-in.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\na\t\tPROC\tEXPORT\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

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
    with tempfile.TemporaryDirectory(prefix="mpwmake-dotvar-") as tmp:
        root = Path(tmp)
        (root / "src").mkdir()
        (root / "src" / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (root / "b.aii").write_text(SRC, encoding="ascii", newline="\n")
        (root / "vars").write_text("set Src.Dir(1meg)\t:src:\t;export Src.Dir(1meg)\n"
                                   "set V.2 two ;export V.2\n", encoding="ascii", newline="\n")
        (root / "Makefile").write_text(
            "app ƒ {Src.Dir(1meg)}a.aii\n"
            "\tasmIIGS {Src.Dir(1meg)}a.aii -o app.{V.2}\n"
            "\tasmIIGS {Src.Dir(1meg)}a.aii -o app\n"
            "b.o ƒ b.aii\n"
            "\tasmIIGS b.aii -o b.o\n"
            ".x ƒ .aii\n"
            "\tasmIIGS {Default}.aii -o {Default}.x\n", encoding="utf-8", newline="\n")

        def run(target: str):
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(root),
                                   "--vars-script", str(root / "vars"),
                                   "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=root, capture_output=True, text=True, timeout=120)

        r = run("app")
        msg = (r.stderr + r.stdout).strip()[-200:]
        check("{Src.Dir(1meg)}a.aii is :src:a.aii", r.returncode == 0 and (root / "app").is_file(),
              msg)
        check("{V.2} expands in a command", (root / "app.two").is_file(),
              " ".join(sorted(p.name for p in root.iterdir())))
        r = run("b.x")
        check("{Default}.aii is still the built-in", r.returncode == 0 and (root / "b.x").is_file(),
              (r.stderr + r.stdout).strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
