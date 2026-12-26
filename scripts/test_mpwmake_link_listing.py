#!/usr/bin/env python3
"""MPW LinkIIGS `-l >file` writes the link map to the file.  GSOS61-72.

In MPW LinkIIGS `-l` is a bare switch: the link map goes to standard output, and
the GS/OS makefiles redirect it, always.  GSToolbox/MenuMgr and ControlMgr:
`Linkiigs -l >map ...`; NoteSeq/NoteSynth/Midi drivers: `-l > {LstDir}link.lst`;
A.U.G/CtlPanel/MonitorCDEV `-l -s >Monitor.map`; A.U.G/ADU `-l -s > map`;
Apple.Bowl `-l >Bowl.map`.  linkiigs's `-l NAME` links a library, so mpwmake
passed `>map` on as a library name: "Library not found: >map", and the link
failed (TOOL015 Menu Manager, TOOL016 Control Manager).

mpwmake: `-l` followed by a redirection, another option or nothing is MPW's
listing switch.  Its redirection target gets linkiigs's map (`-m FILE`); an `-s`
right after it belongs to the listing and is dropped.  `-l NAME` still links a
library (test_mpwmake.py).

Checks, on one object `a.obj`:
  - `LinkIIGS -l >map a.obj -o o1 -t TOL` builds o1, writes map, and o1 equals a
    plain `LinkIIGS a.obj -o ref -t TOL`;
  - `LinkIIGS a.obj -l -s > map2 -o o2 -t TOL` (redirection with a space, -s) the same.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tJSL\tsub\n\t\tRTL\n\t\tENDP\nsub\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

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
    with tempfile.TemporaryDirectory(prefix="mpwmake-lst-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(
            "a.obj ƒ a.aii\n\tAsmIIGS a.aii -o a.obj\n"
            "ref ƒ a.obj\n\tLinkIIGS a.obj -o ref -t TOL\n"
            "o1 ƒ a.obj\n\tLinkIIGS -l >map a.obj -o o1 -t TOL\n"
            "o2 ƒ a.obj\n\tLinkIIGS a.obj -l -s > map2 -o o2 -t TOL\n", encoding="utf-8", newline="\n")

        def run(target: str) -> subprocess.CompletedProcess:
            return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                                   "--target", target, "--root", str(cwd), "--asmiigs", str(a.asmiigs.resolve()),
                                   "--linkiigs", str(a.linkiigs.resolve())],
                                  cwd=cwd, capture_output=True, text=True, timeout=120)

        r = run("ref")
        check("plain LinkIIGS builds", r.returncode == 0 and (cwd / "ref").exists(),
              (r.stdout + r.stderr).strip()[-160:])
        ref = (cwd / "ref").read_bytes() if (cwd / "ref").exists() else None
        for target, mp, line in (("o1", "map", "-l >map"), ("o2", "map2", "-l -s > map2")):
            r = run(target)
            out = cwd / target
            check(f"LinkIIGS {line}: builds", r.returncode == 0 and out.exists(), (r.stdout + r.stderr).strip()[-160:])
            check(f"LinkIIGS {line}: writes {mp}", (cwd / mp).is_file() and (cwd / mp).stat().st_size > 0)
            check(f"LinkIIGS {line}: same load file as without the listing",
                  out.exists() and ref is not None and out.read_bytes() == ref)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
