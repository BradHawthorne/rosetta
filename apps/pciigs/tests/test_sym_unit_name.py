#!/usr/bin/env python3
"""A unit's `.sym` is named after the unit, in the output's folder.  Ledger PC-26.

`uses u` looks for `u.sym` (the current folder, each -I folder, the source's folder).  The writer named the
file after the OUTPUT instead (`-o objs/u.p.s` wrote objs/u.p.sym), so a unit compiled to any other name was
never found: the user of the unit got "warning: cannot find symbol file for unit 'u'" and compiled its calls
blind.  MPW makefiles name objects after the source (ToolBoxMisc/Teach: `pascalIIgs -r -saddr uGlobals.p -o
{ObjDir}` -> :objs:uGlobals.p.obj), so GS/OS's Pascal units hit this every time.

Checks:
  * `-o objs/u.p.s` for `unit u` writes objs/u.sym (and no objs/u.p.sym);
  * a program `uses u` compiled with `-I objs` finds it: no "cannot find symbol file" warning;
  * `-o U.s` for `unit U` still writes U.sym (unchanged when the names agree).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

UNIT = ("unit u;\ninterface\nfunction add(a, b: integer): integer;\nimplementation\n"
        "function add(a, b: integer): integer;\nbegin add := a + b end;\nend.\n")
PROG = "program v;\nuses u;\nvar x: integer;\nbegin x := add(1, 2) end.\n"
UNIT2 = "unit U2;\ninterface\nconst k = 3;\nimplementation\nend.\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--pciigs", required=True)
    a = ap.parse_args()
    pc = os.path.abspath(a.pciigs)
    with tempfile.TemporaryDirectory(prefix="pc-symname-") as td:
        objs = os.path.join(td, "objs")
        os.mkdir(objs)
        for name, text in (("u.p", UNIT), ("v.p", PROG), ("U2.p", UNIT2)):
            with open(os.path.join(td, name), "w", newline="\n") as f:
                f.write(text)
        r = subprocess.run([pc, "-o", os.path.join(objs, "u.p.s"), "u.p"], cwd=td, capture_output=True, text=True)
        check("unit u compiles to objs/u.p.s", r.returncode == 0, (r.stderr + r.stdout)[-200:])
        check("objs/u.sym is written", os.path.isfile(os.path.join(objs, "u.sym")), str(sorted(os.listdir(objs))))
        check("no objs/u.p.sym", not os.path.exists(os.path.join(objs, "u.p.sym")))
        sub = os.path.join(td, "elsewhere")
        os.mkdir(sub)
        r = subprocess.run([pc, "-I", objs, "-o", os.path.join(sub, "v.p.s"), os.path.join(td, "v.p")],
                           cwd=sub, capture_output=True, text=True)
        out = r.stderr + r.stdout
        check("a program using u finds it through -I objs", r.returncode == 0 and "cannot find symbol file" not in out,
              out[-200:])
        r = subprocess.run([pc, "-o", os.path.join(td, "U2.s"), "U2.p"], cwd=td, capture_output=True, text=True)
        check("unit U2 -o U2.s still writes U2.sym", r.returncode == 0 and os.path.isfile(os.path.join(td, "U2.sym")))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
