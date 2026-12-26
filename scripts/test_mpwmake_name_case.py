#!/usr/bin/env python3
"""MPW shell variable and built-in names are case-insensitive.  GSOS61-55.

Eight GS/OS makefiles define a variable in one case and use it in another
(`AOPTIONS =` with `{AOptions}` in the four FST makefiles, `ObjDir` with
`{objDIR}` in Teach), and 25 write the suffix-rule built-in as `{Default}`
(A.U.G/CloseView: `AsmIIGS {AOPTIONS} -o {Default}.obj {Default}.aii`).
mpwmake looked names up case-sensitively and stored the built-ins as
`default`, `targdir` and `depdir`, so `{Default}.aii` reached asmiigs
literally: "{Default}.aii: Cannot open input file".

Checks, on CloseView's shape:
  - `{Default}` in a suffix rule is the stem, so `a.obj` is built from a.aii;
  - `{AOptions}` is the variable defined as `AOPTIONS`, so `-d FLAG=7`
    reaches the assembler (a.obj holds 07 00 and no reference to FLAG);
  - `{OBJS}` is `Objs`; a later `objs = ...` redefines the same variable;
  - `{TargDir}` and `{DepDir}` are the built-ins.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC_A = "        MACHINE 65816\nA START\n        DC.W FLAG\n        END\n"
SRC_B = "        MACHINE 65816\nB START\n        RTL\n        END\n"
MAKE = (
    "AOPTIONS = -d FLAG=7\n"
    "Objs = nothing.obj\n"
    "objs = a.obj :sub:b.obj\n"
    "prog ƒ {OBJS}\n"
    "    LinkIIGS -o prog {Objs}\n"
    ".obj ƒ .aii\n"
    "    AsmIIGS {AOptions} -o {TargDir}{Default}.obj {DepDir}{Default}.aii\n"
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
    with tempfile.TemporaryDirectory(prefix="mpwmake-case-") as tmp:
        cwd = Path(tmp)
        (cwd / "sub").mkdir()
        (cwd / "a.aii").write_text(SRC_A, encoding="ascii", newline="\n")
        (cwd / "sub" / "b.aii").write_text(SRC_B, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "prog", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        check("mpwmake builds the target", r.returncode == 0, (r.stderr or r.stdout).strip()[-300:])
        obj = cwd / "a.obj"
        check("{Default} is the stem: a.obj built", obj.is_file())
        check("{TargDir}/{DepDir}: sub/b.obj built", (cwd / "sub" / "b.obj").is_file())
        if obj.is_file():
            data = obj.read_bytes()
            check("{AOptions} is AOPTIONS: FLAG=7 assembled", b"\x07\x00" in data and b"FLAG" not in data)
        check("the link output exists", (cwd / "prog").is_file())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
