#!/usr/bin/env python3
"""A macro call's label is defined by the macro body, not at the call's PC.
Ledger ASM-83.

MPW AsmIIGS and ORCA/M pass the label of a macro call to the macro's label
parameter (`&label PointAddress &y,&x`); the body decides what it is.  GQuit's
PointAddress makes it an equate, `&label equ $E12000+&lineBase+&pixOffset`, an
absolute bank-$E1 screen address.  asmiigs also defined the label at the call's
PC (a relocatable code label) unless ROSETTA_MACRO_LAB_DEFER was set; the body's
equate then gave it the screen address but left it relocatable, so every
`lda #<prog_draw_start` / `lda #^prog_draw_start` carried a relocation record
against an absolute address (GQuit: 10 sites).  The same happened to direct-page
offsets named through stack-frame macros (FrameControl `stz <theResult`).

Checks:
  - `K PA 5` (body: `&label equ $E12000+&y`): `lda #<K` / `lda #^K` assemble to
    A9 05 20 / A9 E1 00 with no relocation record;
  - a macro whose body puts `&label` on its first instruction still defines the
    label at that instruction (`bra L` reaches it);
  - ROSETTA_MACRO_LAB_DEFER=0 changes nothing (the switch was removed, ASM-184).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = """\t\tMACHINE\tM65816
\t\tMacro
&label\t\tPA &y
&label\t\tequ\t$E12000+&y
\t\tEndM
\t\tMacro
&lab\t\tTWO
&lab\t\tnop
\t\tnop
\t\tEndM
\t\tLONGA\tON
p\t\tPROC\tORG $6800
K\t\tPA 5
\t\tlda\t#<K
\t\tlda\t#^K
\t\tbra\tL
\t\tnop
L\t\tTWO
\t\trts
\t\tENDP
\t\tEND
"""


def run(asm: str, dumpiigs: str, tmp: Path, env_val):
    env = dict(os.environ)
    env.pop("ROSETTA_MACRO_LAB_DEFER", None)
    if env_val is not None:
        env["ROSETTA_MACRO_LAB_DEFER"] = env_val
    src, obj, binf = tmp / "m.aii", tmp / "m.obj", tmp / "m.bin"
    src.write_text(SRC, encoding="ascii", newline="\n")
    r1 = subprocess.run([asm, str(src), "-o", str(obj)], capture_output=True, text=True, env=env, timeout=60)
    r2 = subprocess.run([asm, str(src), "--format", "bin", "-o", str(binf)], capture_output=True, text=True,
                        env=env, timeout=60)
    d = subprocess.run([dumpiigs, str(obj)], capture_output=True, text=True, errors="replace").stdout
    relocs = re.findall(r"\$(?:F5|E2|F6|E3|F7) (\w+)", d)
    return r1.returncode, r2.returncode, (binf.read_bytes() if binf.exists() else b""), relocs


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-maclab-") as t:
        tmp = Path(t)
        rc1, rc2, b, relocs = run(a.asmiigs, a.dumpiigs, tmp, None)
        check("assembles", rc1 == 0 and rc2 == 0)
        check("lda #<K is A9 05 20, lda #^K is A9 E1 00", b[0:6] == bytes.fromhex("a90520a9e100"), b[:6].hex())
        check("no relocation record for the equate", relocs == [], relocs)
        # bra L at +6 (2 bytes), nop at +8, L at +9: displacement 1
        check("bra L reaches the label the body puts on its first instruction", b[6:8] == b"\x80\x01", b[6:10].hex())
        rc1, rc2, b, relocs = run(a.asmiigs, a.dumpiigs, tmp, "0")
        check("ROSETTA_MACRO_LAB_DEFER=0 changes nothing (switch removed, ASM-184)",
              relocs == [] and b[0:6] == bytes.fromhex("a90520a9e100"), relocs)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
