#!/usr/bin/env python3
"""A commented-out line inside a continued makefile line drops only itself.  GSOS61-70.

SD.ODDS.N.Ends/All.Macros.Make defines MacroFiles over 41 lines joined by a
trailing `∂`; one of them is commented out:

    MacroFiles =    "{AIIGSIncludes}"M16.ACE ∂
                    ...
                    "{AIIGSIncludes}"m16.gsbug ∂
    #               "{AIIGSIncludes}"M16.HyperXCMD ∂
                    "{AIIGSIncludes}"M16.IntMath ∂
                    ...

mpwmake joined the physical lines first and stripped `#` comments afterwards,
so the comment swallowed IntMath..Window and `Catenate {MacroFiles}` built an
All.Macros that stops after M16.GSBug (no M16.Types, so no PushWord: every
GSToolbox makefile that includes All.Macros failed).  Apple's catenation,
A.U.G/Finder/all.macros, goes on from M16.GSBug to M16.IntMath: MPW drops the
comment and the line's `∂` still continues.

Checks:
  - synthetic: a commented middle line with `∂` drops one file, the rest of the
    list catenates;
  - a comment line WITHOUT `∂` still ends the continued line;
  - (GS/OS tree present) the real All.Macros.Make, run over stub M16.* files,
    catenates them in the section order of Apple's A.U.G/Finder/all.macros.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import corpus_location  # noqa: E402

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def run(a, cwd: Path, makefile: str, target: str, *extra: str) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", makefile, "--target", target,
                           "--root", str(cwd), "--asmiigs", str(a.asmiigs.resolve()),
                           "--linkiigs", str(a.linkiigs.resolve()), *extra],
                          cwd=cwd, capture_output=True, text=True, timeout=120)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="mpwmake-cc-") as tmp:
        cwd = Path(tmp)
        for n in "ABCD":
            (cwd / n).write_bytes(n.encode() + b"\r")
        (cwd / "Makefile").write_text(
            "Files = A ∂\n\tB ∂\n#\tC ∂\n\tD\n"
            "Short = A ∂\n#\tB\nOther = C\n"
            "out ƒ\n\tCatenate {Files} > out\n"
            "out2 ƒ\n\tCatenate {Short} > out2\n", encoding="utf-8", newline="\r")
        r = run(a, cwd, "Makefile", "out")
        got = (cwd / "out").read_bytes() if (cwd / "out").exists() else None
        check("commented middle line with continuation: A B D catenated", got == b"A\rB\rD\r",
              f"{got!r} {(r.stdout + r.stderr).strip()[-120:]}")
        r = run(a, cwd, "Makefile", "out2")
        got = (cwd / "out2").read_bytes() if (cwd / "out2").exists() else None
        check("comment line without continuation ends the continued line: A only", got == b"A\r",
              f"{got!r} {(r.stdout + r.stderr).strip()[-120:]}")

    root = corpus_location.find_corpus()
    if not root:
        print("  SKIP  All.Macros.Make (GS/OS tree absent)")
    else:
        mk = Path(root, "SD.ODDS.N.Ends", "All.Macros.Make")
        apple = Path(root, "A.U.G", "Finder", "all.macros").read_bytes().decode("mac_roman")
        # Apple's section headers: `; File:  M16.x`, and `* M16.Debug` for the one written in the other style.
        want = [m.lower() for m in re.findall(r"(?m)^(?:; *File: *|\* *)(M16\.\S+)", apple.replace("\r", "\n"))]
        # the MacroFiles assignment: its physical lines up to the first blank one, minus the commented-out one
        block = mk.read_bytes().decode("mac_roman").replace("\r", "\n").split("\n\n")[0]
        names = [m.group(1) for line in block.split("\n") if not line.lstrip().startswith("#")
                 for m in [re.search(r'"\{AIIGSIncludes\}"(\S+)', line)] if m]
        with tempfile.TemporaryDirectory(prefix="mpwmake-am-") as tmp:
            cwd = Path(tmp)
            inc = cwd / "inc"
            inc.mkdir()
            for n in names:
                (inc / n).write_bytes(f"; File:  {n}\r".encode())
            (cwd / "All.Macros.Make").write_bytes(mk.read_bytes())
            r = run(a, cwd, "All.Macros.Make", "All.Macros", "--var", "AIIGSIncludes=" + str(inc) + os.sep)
            out = inc / "All.Macros"
            got = ([m.lower() for m in re.findall(r"File: *(\S+)", out.read_text(encoding="latin-1"))]
                   if out.exists() else [])
            check("All.Macros.Make catenates every uncommented MacroFiles entry, in order",
                  got == [n.lower() for n in names],
                  f"{len(got)} of {len(names)} {(r.stdout + r.stderr).strip()[-100:]}")
            # Apple's file has no header for M16.Util2 (and no HyperXCMD): compare the sections it names
            seen = [g for g in got if g in want]
            check("the catenation follows the section order of Apple's all.macros", seen == want,
                  f"{len(seen)} of {len(want)} sections")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
