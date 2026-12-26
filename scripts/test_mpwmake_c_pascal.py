#!/usr/bin/env python3
"""mpwmake runs MPW `CIIgs` with cciigs and `PascalIIgs` with pciigs.  Ledger GSOS61-106.

Owner decision (gsos61 evidence/DECISIONS_2026-10-26.md, decision 9): the GS/OS C and Pascal deliverables are
built with cciigs and pciigs.  Their makefiles call Apple's MPW-hosted compilers, which write an object file;
cciigs and pciigs write assembly.  mpwmake runs both through ONE path: compile to `<object>.s` beside the object,
then asmiigs it to the object.  The object is the `-o` file, the `-o` folder (`objs:`) plus `<source leaf>.obj`,
or `<source>.obj` when there is no `-o` (LogonCDEV `CIIGS {default}.c` makes `{default}.c.obj`).

Checks:
  * `CIIgs t.c` writes t.c.obj, byte-identical to cciigs -S --std=c89 --shape=mpw then asmiigs run by hand;
  * `CIIgs -d VAL=7 d.c -o d.obj` defines VAL (the same file without -d does not build);
  * `PascalIIgs -r -saddr u.p -o objs:` writes objs:u.p.obj (a unit; its symbol file goes to objs:);
  * `PascalIIgs v.p -o objs:` compiles a program that `uses u`, found in objs:;
  * a source that does not compile stops the make, naming cciigs;
  * an option mpwmake does not know stops the make, naming the option;
  * without --cciigs, `CIIgs` is still MISSING-TOOL.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

FILES = {
    "t.c": "int g;\nint add(int a, int b) { g = a; return a + b; }\n",
    "d.c": "int v = VAL;\n",
    "bad.c": "int f( { return 0; }\n",
    "u.p": ("unit u;\ninterface\nfunction add(a, b: integer): integer;\nimplementation\n"
            "function add(a, b: integer): integer;\nbegin add := a + b end;\nend.\n"),
    "v.p": "program v;\nuses u;\nvar x: integer;\nbegin x := add(1, 2) end.\n",
}
MAKE = """t.c.obj ƒ t.c
\tCIIgs t.c
d.obj ƒ d.c
\tCIIgs -d VAL=7 d.c -o d.obj
nod.obj ƒ d.c
\tCIIgs d.c -o nod.obj
bad.obj ƒ bad.c
\tCIIgs bad.c -o bad.obj
odd.obj ƒ t.c
\tCIIgs -zz t.c -o odd.obj
objs:u.p.obj ƒ u.p
\tPascalIIgs -r -saddr u.p -o objs:
objs:v.p.obj ƒ v.p objs:u.p.obj
\tPascalIIgs v.p -o objs:
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    for n in ("asmiigs", "linkiigs", "cciigs", "pciigs", "mpwmake"):
        ap.add_argument("--" + n, type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-cp-") as tmp:
        cwd = Path(tmp)
        for name, text in FILES.items():
            (cwd / name).write_text(text, encoding="ascii", newline="\n")
        (cwd / "objs").mkdir()
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")

        def make(target: str, compilers=True):
            cmd = [sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile", "--target", target,
                   "--root", str(cwd), "--asmiigs", str(a.asmiigs.resolve()),
                   "--linkiigs", str(a.linkiigs.resolve())]
            if compilers:
                cmd += ["--cciigs", str(a.cciigs.resolve()), "--pciigs", str(a.pciigs.resolve())]
            r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=120)
            return r.returncode, (r.stderr + r.stdout).strip()

        rc, msg = make("t.c.obj")
        obj = cwd / "t.c.obj"
        check("CIIgs t.c writes t.c.obj", rc == 0 and obj.is_file(), msg[-200:])
        ref_s, ref_o = cwd / "ref.s", cwd / "ref.obj"
        subprocess.run([str(a.cciigs.resolve()), "-S", "--std=c89", "--shape=mpw", str(cwd / "t.c"), "-o", str(ref_s)],
                       cwd=cwd, capture_output=True)
        subprocess.run([str(a.asmiigs.resolve()), str(ref_s), "-o", str(ref_o)], cwd=cwd, capture_output=True)
        check("t.c.obj equals cciigs -S then asmiigs by hand",
              obj.is_file() and ref_o.is_file() and obj.read_bytes() == ref_o.read_bytes())

        rc, msg = make("d.obj")
        check("CIIgs -d VAL=7 defines VAL", rc == 0 and (cwd / "d.obj").is_file(), msg[-200:])
        rc, msg = make("nod.obj")
        check("the same source without -d does not build", rc != 0, msg[-120:])

        rc, msg = make("objs:u.p.obj")
        check("PascalIIgs -r -saddr u.p -o objs: writes objs:u.p.obj",
              rc == 0 and (cwd / "objs" / "u.p.obj").is_file(), msg[-200:])
        rc, msg = make("objs:v.p.obj")
        check("PascalIIgs v.p (uses u) finds the unit in objs:",
              rc == 0 and (cwd / "objs" / "v.p.obj").is_file()
              and "cannot find symbol file" not in msg, msg[-200:])

        rc, msg = make("bad.obj")
        check("a compile error stops the make, naming cciigs", rc != 0 and "cciigs exited" in msg, msg[-200:])
        rc, msg = make("odd.obj")
        check("an unknown option stops the make, naming it", rc != 0 and "-zz" in msg, msg[-200:])
        rc, msg = make("d.obj", compilers=False)
        check("without --cciigs, CIIgs is MISSING-TOOL", rc != 0 and "MISSING-TOOL" in msg, msg[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
