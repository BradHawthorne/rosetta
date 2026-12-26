#!/usr/bin/env python3
"""MPW `Unset NAME...` in a recipe.  Ledger GSOS61-96.

GS.OS/MakeFiles/make.os ends each assembly rule with `unset AsmOptions` (and its link
with `unset LnkOptions`), after a one-line If that may have set it for a listing:

    if "{ListFlag}" || "{ListPartFlag}" == "devdisp"; set AsmOptions "-l ..."; end
    Asmiigs {DeviceDispatcher}NewDispatcher.Src -o {Object}NewDispatcher.Obj ... {AsmOptions}
    unset AsmOptions

make.MSDos does the same with `unset tmpAsmOptions`.  mpwmake stopped at the first one
(MISSING-TOOL unset), so GS/OS itself never built.  Unset removes the variables; an
unset name then expands to nothing (GSOS61-58).

Checks (Echo shows the expansion):
  - after `Set Opt x` and `Unset Opt`, `{Opt}` is empty in the same rule and in a later one;
  - `Unset A B` removes both; the name is case-insensitive (`unset opt`);
  - Unset of a name that was never set is not an error;
  - a variable Unset leaves alone still expands.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

F = "ƒ"
MAKE = (
    f"all {F} first second\n"
    "    Echo done\n"
    f"first {F}\n"
    "    Set Opt x\n"
    "    Set A a\n"
    "    Set B b\n"
    "    Set Keep k\n"
    "    Echo \"1[{Opt}]\"\n"
    "    unset opt\n"
    "    Echo \"2[{Opt}]\"\n"
    "    Unset A B\n"
    "    Unset Never\n"
    "    Echo \"3[{A}{B}][{Keep}]\"\n"
    f"second {F}\n"
    "    Echo \"4[{Opt}][{Keep}]\"\n"
)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-unset-") as tmp:
        cwd = Path(tmp)
        (cwd / "Make").write_text(MAKE, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Make",
                            "--target", "all", "--root", str(cwd)],
                           cwd=cwd, capture_output=True, text=True, encoding="utf-8",
                           errors="replace", timeout=60)
        out = r.stdout + r.stderr
        check("the make runs", r.returncode == 0, out.strip()[-200:])
        lines = [l.strip() for l in out.splitlines()]
        check("Set took effect: 1[x]", "1[x]" in lines)
        check("unset opt (case-insensitive): 2[]", "2[]" in lines)
        check("Unset A B, Unset Never; Keep stays: 3[][k]", "3[][k]" in lines)
        check("a later rule: 4[][k]", "4[][k]" in lines)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
