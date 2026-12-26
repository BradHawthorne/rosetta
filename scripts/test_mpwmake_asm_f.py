#!/usr/bin/env python3
"""MPW AsmIIGS `-f` changes no output byte: mpwmake drops it.  GSOS61-92.

Six makefile lines pass it (GS.OS/FSTs/AppleShare, SCSI.Manager(1meg)'s
Make.Mgr.list, the two MIDI drivers, NoteSeq, NoteSynth), and mpwmake refused
it as an untranslated option.  Measured: with -f dropped,
GS.OS/FSTs/AppleShare/MakeFile (with Src/JudgeName.aii added after
sendpacket.o, the module Apple's image carries and the makefile omits) builds
an AppleShare.FST byte-identical to Apple's Disk_4 SYSTEM/FSTS/APPLESHARE.FST,
19,948 bytes (rosetta_v3 ASM-149..153, LNK-48).

Checks: a makefile step `AsmIIGS -f -o u.obj u.aii`
  - succeeds;
  - writes the same object as `asmiigs u.aii -o ref.obj`.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tLDA\t#1\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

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
    with tempfile.TemporaryDirectory(prefix="mpwmake-f-") as tmp:
        cwd = Path(tmp)
        (cwd / "u.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text("u.obj ƒ u.aii\n\tAsmIIGS -f -o u.obj u.aii\n",
                                      encoding="utf-8", newline="\n")
        r = subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile", "--target", "u.obj",
                            "--root", str(cwd), "--asmiigs", str(a.asmiigs.resolve()),
                            "--linkiigs", str(a.linkiigs.resolve())],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        check("AsmIIGS -f: the step succeeds", r.returncode == 0 and (cwd / "u.obj").exists(),
              (r.stdout + r.stderr).strip()[-160:])
        subprocess.run([str(a.asmiigs), "u.aii", "-o", "ref.obj"], cwd=cwd, capture_output=True)
        same = (cwd / "u.obj").exists() and (cwd / "u.obj").read_bytes() == (cwd / "ref.obj").read_bytes()
        check("same object as asmiigs without -f", same)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
