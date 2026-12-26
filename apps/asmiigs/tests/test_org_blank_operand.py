#!/usr/bin/env python3
"""Blanks after a PROC's `org` keyword never start a comment.  Ledger ASM-159.

Three comment rules read the operand field of a line: a double TAB, a single TAB before a word,
and a run of four or more blanks before a word.  The single-TAB rule already let a TAB after a
segment directive's `org` through; the other two cut the value off, and the segment was written
with ORG 0.  GS.OS:

    Cache.Src         cashseg_header<TAB>proc<TAB>org<TAB><TAB>cashseg_org-header_length
    B00segr.s.src     b00segr_header  PROC<TAB>org     b00segr_org-header_length
    be0segr.s.src     the same, for bank $E0

Apple's GS.OS holds each of those headers $30 below its code; with ORG 0 the linker could not
place them, and the Bank0, Dispatcher and Cache groups each came out 7 or 11 bytes short.

Checks (`hl equ $30`, `borg equ $A280`; the PROC's ORG field must be $A250):
  * `org<TAB><TAB>borg-hl`, `org<5 blanks>borg-hl`, `org<TAB>borg-hl`, `org borg-hl`;
  * the same with a trailing comment after the value, which is still a comment;
  * `org<5 blanks>$1000` keeps $1000 (the blank rule never cut a number, but it must stay so).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

PRELUDE = "hl\tequ\t$30\nborg\tequ\t$00a280\n"
CASES = [
    ("org, two TABs", "org\t\tborg-hl", 0xA250),
    ("org, five blanks", "org     borg-hl", 0xA250),
    ("org, one TAB", "org\tborg-hl", 0xA250),
    ("org, one blank", "org borg-hl", 0xA250),
    ("two TABs, then a TAB comment", "org\t\tborg-hl\t\tthe header", 0xA250),
    ("five blanks, then a blank comment", "org     borg-hl      the header", 0xA250),
    ("five blanks before a number", "org     $1000", 0x1000),
]

failures: list[str] = []


def proc_org(obj: bytes, name: str) -> int | None:
    pos = 0
    while pos + 0x2C <= len(obj):
        bytecnt = struct.unpack_from("<I", obj, pos)[0]
        if bytecnt == 0:
            break
        org = struct.unpack_from("<I", obj, pos + 0x18)[0]
        dispname = struct.unpack_from("<H", obj, pos + 0x28)[0]
        n = obj[pos + dispname + 10]
        if obj[pos + dispname + 11:pos + dispname + 11 + n].decode("latin-1") == name:
            return org
        pos += bytecnt
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = str(Path(a.asmiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-orgblank-") as t:
        tmp = Path(t)
        for label, operand, want in CASES:
            src = f"{PRELUDE}HDR\tproc\t{operand}\n\tdc.w\t1\n\tendp\n\tend\n"
            (tmp / "t.aii").write_text(src, encoding="ascii", newline="\n")
            obj = tmp / "t.obj"
            obj.unlink(missing_ok=True)
            r = subprocess.run([asm, "t.aii", "-o", "t.obj"], cwd=tmp, capture_output=True, text=True)
            got = proc_org(obj.read_bytes(), "HDR") if r.returncode == 0 and obj.is_file() else None
            ok = got == want
            print(f"  {'PASS' if ok else 'FAIL'}  {label}: ORG "
                  + ("none" if got is None else f"${got:X}") + f" (want ${want:X})"
                  + ("" if r.returncode == 0 else "  " + (r.stdout + r.stderr).strip()[-160:]))
            if not ok:
                failures.append(label)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
