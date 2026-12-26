#!/usr/bin/env python3
"""A target named only on commandless `ƒƒ` lines is built by its default rule.  Ledger GSOS61-101.

GS.OS/SetupFiles/ATInit/MakeFile has

    Objects  =  atinit.oii atstart.oii
    .oii     ƒ  .aii
        asmiigs {aiigsoptions} -o {Default}.oii {Default}.aii
    atinit   ƒ  atinit.oii
        linkiigs -o {Targ} {Targ}.oii
    {Objects}   ƒƒ  MakeFile
    atstart.oii ƒƒ  ::ASP:atp.equates.inc ::ASP:global.equates.inc

No `ƒƒ` line gives commands, so MPW Make builds atinit.oii by `.oii ƒ .aii`.
mpwmake did that for a commandless `ƒ` rule (GSOS61-57) but not for `ƒƒ`, so
atinit.oii was never assembled: "Cannot read input file: atinit.oii".  ATRom and
ATRam/ATStart have the same form.

Checks:
  - `app ƒ a.oii` with `a.oii ƒƒ Makefile` and `.oii ƒ .aii`: a.oii is assembled, app links;
  - a `ƒƒ` target that has its own commands still runs them, not the default rule.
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
    with tempfile.TemporaryDirectory(prefix="mpwmake-multidef-") as tmp:
        root = Path(tmp)
        for n in ("a.aii", "b.aii"):
            (root / n).write_text(SRC, encoding="ascii", newline="\n")
        (root / "Makefile").write_text(
            "Objects = a.oii\n"
            ".oii ƒ .aii\n"
            "\tasmIIGS -o {Default}.oii {Default}.aii\n"
            "app ƒ a.oii\n"
            "\tlinkIIGS -o {Targ} a.oii\n"
            "{Objects} ƒƒ Makefile\n"
            "b.oii ƒƒ b.aii\n"
            "\tasmIIGS -o b.own b.aii\n"
            "\tasmIIGS -o b.oii b.aii\n"
            "both ƒ app b.oii\n", encoding="utf-8", newline="\n")

        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "both", "--root", str(root),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=root, capture_output=True, text=True, timeout=120)
        msg = (r.stderr + r.stdout).strip()[-200:]
        names = " ".join(sorted(p.name for p in root.iterdir()))
        check("make succeeds", r.returncode == 0, msg)
        check("a.oii (commandless ƒƒ) is assembled by .oii ƒ .aii", (root / "a.oii").is_file(), names)
        check("app links", (root / "app").is_file(), names)
        check("b.oii's own ƒƒ commands run", (root / "b.own").is_file(), names)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
