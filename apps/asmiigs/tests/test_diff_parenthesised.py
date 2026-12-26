#!/usr/bin/env python3
"""A parenthesised difference of two imports reaches the linker.  Ledger ASM-140.

A.U.G/Finder/Main.aii FinderStartUp:

        ldx     #(EndDynamRAM-StartDynamRAM)-2
        ldx     #(EndZeroRAM-StartZeroRAM)-2

Both names are IMPORTs (data.aii exports them).  ASM-71 sends a difference of
two names to the linker, but its classifier took only a flat additive
expression, with at most one pair of parentheses around the whole operand.
`(E-S)-2` fell outside it: each import counted as 0, the object held `-2`
($FFFE) with no record, and Apple's FINDER has `ldx #$0070` / `#$0623`.

Checks (a.aii imports S and E; b.aii exports them $72 bytes apart):
  - `ldx #(E-S)-2` links to $0070;
  - `ldx #-(S-E)` (a minus before the parentheses) links to $0072;
  - `ldx #((E-S))+1` (nested) links to $0073;
  - `ldx #E-S-2` (flat, ASM-71 already) links to $0070.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

A = ("\tMACHINE\tM65816\n\tLONGA\tON\n\tLONGI\tON\nA\tPROC\tEXPORT\n\tIMPORT\tS\n\tIMPORT\tE\n"
     "\tldx\t#(E-S)-2\n\tldx\t#-(S-E)\n\tldx\t#((E-S))+1\n\tldx\t#E-S-2\n\trtl\n\tENDP\n\tEND\n")
B = ("\tMACHINE\tM65816\nB\tPROC\tEXPORT\n\tEXPORT\tS\n\tEXPORT\tE\nS\n\tds\t$72\nE\n\tnop\n\tENDP\n\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-pdiff-") as tmp:
        for n, src in (("a", A), ("b", B)):
            open(os.path.join(tmp, n + ".aii"), "w", encoding="ascii", newline="\n").write(src)
            r = subprocess.run([a.asmiigs, n + ".aii", "-o", n + ".omf"], cwd=tmp, capture_output=True, text=True)
            check(f"{n}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        r = subprocess.run([a.linkiigs, "a.omf", "b.omf", "--format", "binary", "-o", "out.bin"], cwd=tmp,
                           capture_output=True, text=True)
        img = open(os.path.join(tmp, "out.bin"), "rb").read() if os.path.isfile(os.path.join(tmp, "out.bin")) else b""
        check("links", r.returncode == 0 and len(img) >= 12, (r.stdout + r.stderr).strip()[-200:])
        got = [int.from_bytes(img[i + 1:i + 3], "little") for i in range(0, 12, 3)] if len(img) >= 12 else []
        want = [0x70, 0x72, 0x73, 0x70]
        for i, (label, w) in enumerate(zip(["ldx #(E-S)-2", "ldx #-(S-E)", "ldx #((E-S))+1", "ldx #E-S-2 (flat)"],
                                           want)):
            g = got[i] if i < len(got) else None
            check(f"{label} links to ${w:04X}", g == w and img[3 * i] == 0xA2, f"got {g if g is None else hex(g)}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
