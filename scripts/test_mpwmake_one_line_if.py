#!/usr/bin/env python3
"""A recipe `If` written on one line, `if cond; command; end`.  Ledger GSOS61-94.

GS.OS/MakeFiles/make.os, make.p8, make.console and make.QuickConsole write their listing
switches on one line:

    if "{ListFlag}" || "{ListPartFlag}" == "bank0"; set AsmOptions "-l -m -lo {Listings}..."; end
    if "{ListFlag}"; Set AsmOptions "-l -m -lo ∂"{Listings}∂"P8.lst"; end

The MPW shell separates commands with `;`, so this is an If block like one written on three
lines.  mpwmake read each recipe line as one command, found no End line and stopped with
"If without End" before building anything, so GS/OS itself (make.os) never built.

Checks (Sym and Two are assembled into the object):
  - a false one-line If skips its command: Sym stays 1;
  - a true one-line If with Else takes the If arm: Two is 3;
  - an Else arm is taken when the condition is false: Three is 5;
  - `||` and `==` in the condition, and an ∂-escaped quote inside the command, as in
    make.os and make.p8, parse;
  - an unclosed one-line If (`if 1; set X 2`) is still refused.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        MACHINE 65816\nA START\n        DC.W $1230+Sym\n        DC.W $4560+Two\n"
       "        DC.W $7890+Three\n        END\n")

MAKEFILE = (
    "prog ƒ a.aii\n"
    "    Set Sym 1\n"
    "    Set On 1\n"
    "    if \"{ListFlag}\" || \"{ListPartFlag}\" == \"bank0\"; set Sym 2; end\n"
    "    if \"{ListFlag}\"; Set Opt \"-l -m -lo ∂\"{Listings}∂\"P8.lst\"; end\n"
    "    if \"{On}\"; set Two 3; else; set Two 4; end\n"
    "    if \"{ListFlag}\"; set Three 6; else; set Three 5; end\n"
    "    AsmIIGS -d Sym={Sym} -d Two={Two} -d Three={Three} a.aii -o prog\n"
)

BAD = ("prog ƒ a.aii\n"
       "    if 1; set X 2\n"
       "    AsmIIGS a.aii -o prog\n")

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

    def make(cwd: Path, text: str) -> subprocess.CompletedProcess[str]:
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        (cwd / "Makefile").write_text(text, encoding="utf-8", newline="\n")
        return subprocess.run([sys.executable, str(a.mpwmake.resolve()), "--file", "Makefile",
                               "--target", "prog", "--root", str(cwd),
                               "--asmiigs", str(a.asmiigs.resolve())],
                              cwd=cwd, capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=120)

    with tempfile.TemporaryDirectory(prefix="mpwmake-if1-") as tmp:
        cwd = Path(tmp)
        r = make(cwd, MAKEFILE)
        out = (r.stdout + r.stderr).strip()
        check("the make runs", r.returncode == 0, out[-200:])
        data = (cwd / "prog").read_bytes() if (cwd / "prog").exists() else b""
        check("false one-line If skipped: Sym = 1", b"\x31\x12" in data)
        check("true one-line If with Else: Two = 3", b"\x63\x45" in data)
        check("false one-line If with Else: Three = 5", b"\x95\x78" in data)
    with tempfile.TemporaryDirectory(prefix="mpwmake-if1-") as tmp:
        cwd = Path(tmp)
        r = make(cwd, BAD)
        out = (r.stdout + r.stderr).strip()
        check("an unclosed one-line If is refused",
              r.returncode != 0 and "If without End" in out, out[-160:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
