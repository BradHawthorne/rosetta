#!/usr/bin/env python3
"""`--asm-flag F` passes F to every AsmIIGS command a makefile runs.  Ledger GSOS61-103.

The gsos61 make sweep asks which Apple sources each byte-identical product was built from, so an
asm corpus row with only warnings (UNVERIFIED) can be credited to the product that contains it.
asmiigs writes that list with `-MD` (a Make dependency file beside the object: the source and every
file it includes).  mpwmake had no way to add a flag to the commands a makefile spells.

Checks (a makefile `t.obj ƒ t.aii inc.aii` / `AsmIIGS t.aii -o t.obj`; t.aii includes inc.aii):
  - with `--asm-flag -MD` the make passes, t.obj is written, and t.d names t.aii and inc.aii;
  - without it no t.d is written (the flag is not on by default);
  - the object is the same either way (the flag adds an output, it does not change one);
  - `--asm-flag` is repeatable: `-MD` and `--no-branch-expand` together still write t.d.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

INC = "value\tequ\t$1234\n"
SRC = "\tMACHINE\tM65816\n\tinclude\t'inc.aii'\nmain\tPROC\n\tLONGA\tON\n\tlda\t#value\n\trtl\n\tENDP\n\tEND\n"
MAKE = "t.obj ƒ t.aii inc.aii\n\tAsmIIGS t.aii -o t.obj\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    objs = {}
    for label, flags in (("with -MD", ["-MD"]), ("without", []),
                         ("two flags", ["-MD", "--no-branch-expand"])):
        with tempfile.TemporaryDirectory(prefix="mpwmake-asmflag-") as tmp:
            cwd = Path(tmp)
            (cwd / "inc.aii").write_text(INC, encoding="ascii", newline="\n")
            (cwd / "t.aii").write_text(SRC, encoding="ascii", newline="\n")
            (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
            cmd = [sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile", "--target", "t.obj",
                   "--root", str(cwd), "--asmiigs", str(a.asmiigs.resolve())]
            for f in flags:
                cmd.append(f"--asm-flag={f}")
            r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=120)
            check(f"{label}: make passes", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
            obj = cwd / "t.obj"
            objs[label] = obj.read_bytes() if obj.is_file() else None
            d = cwd / "t.d"
            if "-MD" in flags:
                text = d.read_text(encoding="utf-8", errors="replace") if d.is_file() else ""
                check(f"{label}: t.d names t.aii and inc.aii",
                      "t.aii" in text and "inc.aii" in text, text[-200:])
            else:
                check(f"{label}: no t.d", not d.exists())
    check("object unchanged by -MD", objs["with -MD"] is not None and objs["with -MD"] == objs["without"])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
