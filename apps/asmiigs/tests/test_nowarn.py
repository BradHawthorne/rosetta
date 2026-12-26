#!/usr/bin/env python3
"""MPW Asm `-w` and PRINT [NO]WARN.  Ledger ASM-245.

MPW 3.0 Reference vol. 2 p. 24 (Asm): "-w  Suppress warning messages (same as
PRINT NOWARN)".  MPW IIGS AsmIIGS takes it (GS.OS/MakeFiles/make.atrom,
Make.DOS3.3.FST, GSToolbox/StdFile/makefile), and its sources bracket code with
`Print NoWarn` / `Print Warn` (GS.OS/P8/MliSrc.aii).  asmiigs refused -w as an
unknown option and ignored PRINT NOWARN.

Checks:
  - a source with a warning prints it by default;
  - with -w (before or after the source name) it prints no warning, exit 0,
    and the object is byte-identical;
  - PRINT NOWARN hides a warning; a later PRINT ON,WARN shows the next one.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-nowarn-") as tmp:
        src = os.path.join(tmp, "w.aii")
        with open(src, "w", newline="\n") as f:
            f.write("Main\tPROC\n\tlda\tundefined1\n\trts\n\tENDP\n\tEND\n")
        runs = {}
        for tag, args in (("d", [src]), ("w1", ["-w", src]), ("w2", [src, "-w"])):
            obj = os.path.join(tmp, tag + ".o")
            r = subprocess.run([a.asmiigs, *args, "-o", obj], cwd=tmp, capture_output=True, text=True)
            runs[tag] = (r.returncode, (r.stdout + r.stderr), open(obj, "rb").read() if os.path.exists(obj) else b"")
        check("default: the warning is printed", runs["d"][0] == 0 and "undefined1" in runs["d"][1], runs["d"][1].strip()[:100])
        for tag in ("w1", "w2"):
            rc, out, data = runs[tag]
            check(f"-w ({tag}): rc 0, no warning text", rc == 0 and "warning" not in out.lower(), out.strip()[:100])
            check(f"-w ({tag}): object byte-identical", data == runs["d"][2] and len(data) > 0)
        src2 = os.path.join(tmp, "p.aii")
        with open(src2, "w", newline="\n") as f:
            f.write("Main\tPROC\n\tPRINT\tNOWARN\n\tlda\thidden1\n\tPRINT\tON,WARN\n\tlda\tshown2\n\trts\n\tENDP\n\tEND\n")
        r = subprocess.run([a.asmiigs, src2, "-o", os.path.join(tmp, "p.o")], cwd=tmp, capture_output=True, text=True)
        out = r.stdout + r.stderr
        check("PRINT NOWARN hides a warning", r.returncode == 0 and "hidden1" not in out, out.strip()[:120])
        check("PRINT ON,WARN shows the next one", "shown2" in out)
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
