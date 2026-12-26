#!/usr/bin/env python3
"""Under WITH, a record field comes before a PROC's own label of that name.  Ledger ASM-158.

Apple's GS.OS/FSTs/Pascal/pascal.fst.aii: `p_create_date PROCNAME` / `WITH
globals` stores through `temp` six times, and the PROC ends `temp dc.w 0`.
`globals` is a RECORD whose field `temp` is at $0166.  Apple's Disk_3
SYSTEM/FSTS/PASCAL.FST addresses $0166 at all six sites (`8D 66 01`); we
addressed the PROC's own label, $003C.

asmiigs's three lookups disagreed.  The relocation class and the operand
metadata took the WITH field first, while the value resolver took the PROC-local
label first.  So the value came from one symbol and the addressing mode from
the other: in the fixture below, `sta temp` was `85 04`, direct page with the
label's offset.

Checks (globals RECORD $100: g_a $100, temp $102; PROC P has its own `temp`):
  * `sta temp` before the PROC's label is `8D 02 01`;
  * `sta temp` after it is `8D 02 01`, the same lookup;
  * `sta g_a` is `8D 00 01`;
  * without WITH, `sta temp` is the PROC's label: `8D 05 00`, relocated.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

WITH_SRC = [
    "\t\tMACHINE\tM65816",
    "globals\t\tRECORD\t$100",
    "g_a\t\tdc.w\t0",
    "temp\t\tdc.w\t0",
    "\t\tENDR",
    "P\t\tPROC",
    "\t\tWITH\tglobals",
    "\t\tsta\ttemp",
    "\t\tbra\tskip",
    "temp\t\tdc.w\t0",
    "skip\t\tsta\ttemp",
    "\t\tsta\tg_a",
    "\t\trts",
    "\t\tENDP",
    "\t\tEND",
]
# The same PROC with no WITH: `temp` is the PROC's label.
NO_WITH_SRC = [l for l in WITH_SRC if "WITH" not in l]

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


LISTED = re.compile(r"^\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)\s*(?:\S+\s+)??(sta|bra)\b",
                    re.I)


def code(asm: str, tmp: Path, name: str, lines: list[str]) -> list[bytes]:
    """The bytes of each `sta` line, from the listing, in order."""
    (tmp / f"{name}.aii").write_bytes("\r".join(lines).encode() + b"\r")
    r = subprocess.run([asm, f"{name}.aii", "-o", f"{name}.obj", "-l", f"{name}.lst"], cwd=tmp,
                       capture_output=True, text=True, timeout=60)
    check(f"{name} assembles", r.returncode == 0, (r.stdout + r.stderr)[-300:])
    lst = (tmp / f"{name}.lst").read_bytes().decode("latin-1") if (tmp / f"{name}.lst").is_file() else ""
    out = []
    for line in lst.replace("\r", "\n").split("\n"):
        m = LISTED.match(line)
        if m and m.group(2).lower() == "sta":
            out.append(bytes.fromhex(m.group(1).replace(" ", "")))
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = str(Path(a.asmiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-withfield-") as t:
        tmp = Path(t)
        c = code(asm, tmp, "with", WITH_SRC) + [b""] * 3
        check("before the PROC's label: sta temp = 8D 02 01", c[0] == bytes.fromhex("8d0201"),
              c[0].hex())
        check("after it: sta temp = 8D 02 01", c[1] == bytes.fromhex("8d0201"), c[1].hex())
        check("sta g_a = 8D 00 01", c[2] == bytes.fromhex("8d0001"), c[2].hex())
        n = code(asm, tmp, "nowith", NO_WITH_SRC) + [b""] * 2
        check("without WITH: sta temp = 8D 05 00 (the PROC's label)",
              n[0] == bytes.fromhex("8d0500") and n[1] == bytes.fromhex("8d0500"),
              n[0].hex() + " " + n[1].hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
