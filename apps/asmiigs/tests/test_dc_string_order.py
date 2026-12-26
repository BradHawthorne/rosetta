#!/usr/bin/env python3
"""A field-width literal in dc.w / dc.l is its characters in reading order.  Ledger ASM-153.

Apple's shipped files settle it for data fields:

  - GS.OS/FSTs/AppleShare/Src/Data.aii, FileTypes (through its ftype macro):
        dc.l  'MIDI',$FFFFFFFF   ->  4D 49 44 49 FF FF FF FF  in APPLESHARE.FST
  - GS.OS/Loader/Data.a, Globals:
        boot_flag  dc.w 'GB'     ->  47 42                    in SYSTEM/GS.OS

asmiigs packed the literal as a number and stored it little-endian, so both
came out reversed (`IDIM`, `42 47`).

Checks (listing of one file):
  - dc.w 'GB' is 47 42; dc.w 'GB',3 is 47 42 03 00;
  - dc.l 'MIDI' is 4D 49 44 49; dc.l 'dImg','dCpy' is both strings in order;
  - dc.l $FFFFFFFF beside a string is still a number;
  - unmeasured shapes keep the numeric path: dc.l 'AB' is 42 41 00 00, an
    immediate `lda #'GB'` is A9 42 47, and under MSB ON dc.l 'WXYZ' is the
    high-bit packed constant DA D9 D8 D7.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

T = "\t"
LINES = [
    ("dc.w", "'GB'", "47 42"),
    ("dc.w", "'GB',3", "47 42 03 00"),
    ("dc.l", "'MIDI'", "4D 49 44 49"),
    ("dc.l", "'MIDI',$FFFFFFFF", "4D 49 44 49 FF FF FF FF"),
    ("dc.l", "'dImg','dCpy'", "64 49 6D 67 64 43 70 79"),
    ("dc.l", "'AB'", "42 41 00 00"),
    ("lda", "#'GB'", "A9 42 47"),
    ("msb", "ON", None),
    ("dc.l", "'WXYZ'", "DA D9 D8 D7"),
    ("msb", "OFF", None),
]
SRC = "\n".join([T + T + "MACHINE" + T + "M65816", "P" + T + T + "PROC", T + T + "longa" + T + "on"]
                + [T + T + m + T + o for m, o, _ in LINES]
                + [T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-dcstr-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.o", "-l", "a.lst"], cwd=tmp,
                           capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        p = os.path.join(tmp, "a.lst")
        lst = open(p, encoding="latin-1").read() if os.path.isfile(p) else ""
        # a long dc.l may wrap its bytes onto continuation lines: join them
        got: dict[str, str] = {}
        last = None
        for ln in lst.splitlines():
            m = re.match(r"^\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)\s*\t\t(\S+)\t(\S+)", ln)
            if m:
                last = m.group(3)
                got[last] = m.group(1).strip()
                continue
            m = re.match(r"^\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)\s*$", ln)
            if m and last:
                got[last] += " " + m.group(1).strip()
        for mn, op, want in LINES:
            if want is None:
                continue
            check(f"{mn} {op} is {want}", got.get(op) == want, str(got.get(op)))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
