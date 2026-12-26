#!/usr/bin/env python3
"""AsmIIGS listing options.  GSOS61-59.

MPW AsmIIGS turns a listing on with a bare `-l` and names its file with
`-lo FILE`; `-font NAME,SIZE`, `-pagesize N` and `-print WHAT` format the
printed listing.  The GS/OS makefiles write them so:
  - SetupFiles/ATResponder: `asmiigs {aiigsoptions} -o {Default}.oii -l -lo {Default}.lst {Default}.aii`
  - AppleShareCDEV: `{ASCDEVListFlag}`, documented in the file as `"-l" to
    generate listings, empty otherwise`
  - GSFirmware/Monitor: `AsmIIgs -font monaco,9 -l -pagesize 74 -h Monitor.aii ...`
  - SCSI.Manager(1meg)/Make.Mgr.list: `asmiigs -l -t -font courier,7 -print hdr -f ...`
mpwmake passed `-l` through as asmiigs's `-l FILE`, so `-l -lo x.lst`
listed to a file named `-lo` and `x.lst` became an input ("atresponder.lst:
Cannot open input file").  The other options, whose meaning is not
recorded here (`-unsafe`, `-wi`, `-h`, `-t`, `-f`, `-m`, ...), are not
translated by this unit and still reach asmiigs as written.

Checks:
  - `-l -lo a.lst` writes the listing to a.lst and assembles a.aii;
  - `-lo` before `-l` is the same;
  - a bare `-l` with no `-lo` assembles (no listing file is a build product);
  - `-font courier,7 -pagesize 74 -print hdr` are dropped with their values;
  - the objects are the ones a plain assembly makes.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "        MACHINE 65816\n{n} START\n        LDA #$1234\n        RTL\n        END\n"
MAKE = (
    "prog ƒ a.aii.obj b.aii.obj c.obj\n"
    "    linkiigs -o prog a.aii.obj b.aii.obj c.obj\n"
    "a.aii.obj ƒ a.aii\n"
    "    asmiigs -l -lo a.lst a.aii\n"
    "b.aii.obj ƒ b.aii\n"
    "    asmiigs -lo b.lst -font courier,7 -l -pagesize 74 -print hdr b.aii\n"
    "c.obj ƒ c.aii\n"
    "    asmiigs -l -o c.obj c.aii\n"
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
    with tempfile.TemporaryDirectory(prefix="mpwmake-list-") as tmp:
        cwd = Path(tmp)
        for n in ("a", "b", "c"):
            for f in (n, "ref" + n):
                (cwd / f"{f}.aii").write_text(SRC.format(n=n.upper()), encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(MAKE, encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                            "--target", "prog", "--root", str(cwd),
                            "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        check("mpwmake builds the target", r.returncode == 0, (r.stderr or r.stdout).strip()[-300:])
        lst = cwd / "a.lst"
        check("-l -lo a.lst writes the listing there",
              lst.is_file() and "LDA" in lst.read_text(errors="replace").upper())
        check("-lo b.lst ... -l: the listing is b.lst", (cwd / "b.lst").is_file())
        check("no file named after an option", not any((cwd / n).exists() for n in ("-lo", "-font", "hdr")))
        for name in ("a.aii.obj", "b.aii.obj", "c.obj"):
            ref = cwd / f"ref{name[0]}.obj"
            subprocess.run([str(a.asmiigs.resolve()), f"ref{name[0]}.aii", "-o", str(ref)],
                           cwd=cwd, capture_output=True, text=True, timeout=60)
            obj = cwd / name
            check(f"{name} is the plain assembly",
                  obj.is_file() and ref.is_file() and obj.read_bytes() == ref.read_bytes())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
