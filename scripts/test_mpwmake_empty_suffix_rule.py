#!/usr/bin/env python3
"""`. ƒ .r` is the default rule for a target whose name has no suffix.  Ledger GSOS61-102.

A.U.G/CtlPanel/SoundCDEV/Sounds/Makefile:

    All     ƒƒ  Sounds
    Sounds  ƒƒ  Ahh Chirp Clavichord ... Whoosh
    .       ƒ   .r
        RezIIGS {Default}.r -o {Default} -t $70D80003

A lone `.` is the empty suffix: Ahh is made from Ahh.r.  mpwmake matched a default rule
only when the target ended in its suffix, so `Ahh` had no rule and the make stopped:
"missing dependency Ahh".  Disk_4/SYSTEM/SOUNDS holds all seventeen sounds.

Checks:
  - `All` builds Ahh and Beep from Ahh.r and Beep.r through `. ƒ .r` ({Default} is the name);
    the aggregate Sounds (no Sounds.r) and the file dependency Makefile (no Makefile.r) are not
    made by it;
  - a target with a suffix (`x.obj`) is not made by `. ƒ .r`: "missing dependency".
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

INC = '#define rPString $8006\ntype rPString { pstring; };\n'
SRC = '#include "mytypes.r"\nresource rPString (1) { "%s" };\n'
MAKE = ("All ƒƒ Sounds\n"
        "Sounds ƒƒ Ahh Beep Makefile\n"
        ".  ƒ  .r\n"
        "\treziigs {Default}.r -o {Default} -t $70D80003\n"
        "Odd ƒ x.obj\n"
        "\tduplicate -y x.obj Odd\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--reziigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-dot-") as tmp:
        cwd = Path(tmp) / "w"
        inc = Path(tmp) / "RIIGSIncludes"
        cwd.mkdir()
        inc.mkdir()
        (inc / "mytypes.r").write_text(INC, encoding="ascii", newline="\n")
        for name in ("Ahh", "Beep", "x"):
            (cwd / f"{name}.r").write_text(SRC % name, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")

        def run(target: str):
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd),
                                   "--var", f"RIIGSIncludes={inc}/",
                                   "--reziigs", str(a.reziigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        r = run("All")
        names = " ".join(sorted(p.name for p in cwd.iterdir()))
        check("All builds", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
        check("Ahh made from Ahh.r", (cwd / "Ahh.rsrc").is_file(), names)
        check("Beep made from Beep.r", (cwd / "Beep.rsrc").is_file(), names)
        fork = (cwd / "Ahh.rsrc").read_bytes() if (cwd / "Ahh.rsrc").is_file() else b""
        check("Ahh's fork holds its string", b"\x03Ahh" in fork, fork[-32:].hex())

        r = run("Odd")
        msg = (r.stderr + r.stdout).strip()
        check("x.obj is not made by . ƒ .r", r.returncode != 0 and "x.obj" in msg, msg[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
