#!/usr/bin/env python3
"""MPW LinkIIGS `-w`, `-wN` and `-a NAME=VALUE`.  Ledger M-link-opts.

Four GS/OS makefiles stopped at the link on options mpwmake passed through raw and linkiigs's getopt
refused ("unknown option -- w" / "-- a"):

  - `LinkIIgs -w -x` (A.U.G/CtlPanel/FolderPrivCDEV, LogonCDEV) and `LinkIIgs -w2 -x`
    (SetStartCDEV; A.U.G/Apple.Bowl): MPW's warning switch.  It changes what is printed, not the
    file.  LogonCDEV's makefile notes "-w masks out missing-symbol errors!"; mpwmake drops the
    switch and an unresolved symbol stays an error, on purpose.
  - `LinkIIGS ... -a period=20 -a mask=$0FF7` (ToolBoxMisc/FindFileGS, the only use in the tree).
    DAInterface.asm defines `period equ $0010` and `Mask equ $0FFF` and writes them into the NDA
    header; Apple's shipped FINDFILE (Disk_3/SYSTEM/DESK.ACCS) and the tree's prebuilt FindFile both
    hold 10 00 FF 0F there, so the option left those bytes alone.  Its meaning is not otherwise
    recorded, so mpwmake does not invent one: it drops each `-a NAME=VALUE`, says so on stderr, and
    defines nothing (an object that imports NAME still fails, naming NAME).

Checks:
  - `-w -x`, `-w2 -x` and `-a ... -a ...` links succeed and write the same bytes as a plain `-x` link;
  - mpwmake names each dropped `-a` on stderr;
  - an object importing `period` does not link (the `-a` defined nothing);
  - an unresolved symbol under `-w` still fails the link.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC_A = "        MACHINE 65816\nA START\nperiod  EQU $0010\n        DC.W period\n        DC.W $0FFF\n        RTL\n        END\n"
SRC_I = "        MACHINE 65816\nI START\n        IMPORT period\n        DC.W period\n        RTL\n        END\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))
    if not ok:
        failures.append(label)


def make(a, cwd: Path, recipe: str, target: str):
    mk = f"{target} ƒ a.obj\n    {recipe}\n.obj ƒ .aii\n    AsmIIGS -o {{Default}}.obj {{Default}}.aii\n"
    (cwd / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
    return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                           "--target", target, "--root", str(cwd),
                           "--asmiigs", str(a.asmiigs.resolve()),
                           "--linkiigs", str(a.linkiigs.resolve())],
                          cwd=cwd, capture_output=True, text=True, timeout=120)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    ap.add_argument("--mpwmake", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="mpwmake-linkopts-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC_A, encoding="ascii", newline="\n")
        (cwd / "i.aii").write_text(SRC_I, encoding="ascii", newline="\n")
        outs = {}
        for target, recipe in (
                ("plain", "LinkIIGS -x -o plain a.obj"),
                ("w", "LinkIIgs -w -x -o w a.obj"),
                ("w2", "LinkIIgs -w2 -x -o w2 a.obj"),
                ("aa", "LinkIIGS -x a.obj -a period=20 -a mask=$0FF7 -o aa")):
            r = make(a, cwd, recipe, target)
            check(f"`{recipe}` links", r.returncode == 0, (r.stderr or r.stdout).strip()[-300:])
            if (cwd / target).is_file():
                outs[target] = (cwd / target).read_bytes()
            if target == "aa":
                err = r.stderr + r.stdout
                check("mpwmake names each dropped -a", "-a period=20" in err and "-a mask=$0FF7" in err,
                      err.strip()[-300:])
        base = outs.get("plain")
        for t in ("w", "w2", "aa"):
            check(f"{t}: the same bytes as the plain -x link", base is not None and outs.get(t) == base)
        if base is not None:
            check("the header words are the source's equates (10 00 FF 0F)", b"\x10\x00\xff\x0f" in base)

        mk = ("imp ƒ i.obj\n    LinkIIGS -x i.obj -a period=20 -o imp\n"
              "wun ƒ i.obj\n    LinkIIgs -w -x i.obj -o wun\n"
              ".obj ƒ .aii\n    AsmIIGS -o {Default}.obj {Default}.aii\n")
        (cwd / "Makefile").write_text(mk, encoding="utf-8", newline="\n")
        for target, label in (("imp", "-a defines nothing: an import of period does not link"),
                              ("wun", "-w does not mask an unresolved symbol")):
            r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                "--target", target, "--root", str(cwd),
                                "--asmiigs", str(a.asmiigs.resolve()),
                                "--linkiigs", str(a.linkiigs.resolve())],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            err = r.stderr + r.stdout
            check(label, r.returncode != 0 and "period" in err and "unknown option" not in err,
                  err.strip()[-300:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
