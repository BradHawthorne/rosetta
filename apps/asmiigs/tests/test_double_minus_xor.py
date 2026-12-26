#!/usr/bin/env python3
"""`A--B` is exclusive-or, as in MPW AsmIIGS.  Ledger ASM-127.

A.U.G/Installer/Main.asm:3412   @BootOK  lda #bPreventBoot--$FFFF ; clear Prevent bit
Installer.Equates:550           bPreventBoot equ %0001000000000000

Apple's Installer (Disk_1 INSTALLER, segment Main) has `A9 FF EF`: $1000 XOR $FFFF.  asmiigs read
`--` as minus a negated term (ORCA's double negation), $1000+$FFFF, and emitted `A9 FF 0F`.
Every operator use of `--` in the GS/OS tree means a mask flip: Installer's `and #bit--$FFFF`,
SCSI Driver Mgmt's `eor #'A'--'a'`, SCSI.Manager's `lda #dmaenable--$FF`, serialdrvr's
`AND #mask--$FF`.

Checks: `dc.w $1000--$FFFF` is FF EF; `dc.w 'A'--'a'` is 20 00; `dc.w $F0F0--$0FF0` is 00 FF;
`5- -3` and `5-(-3)` are still 8.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def code_of(d: bytes) -> bytes:
    code, pos = b"", 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        i, end = pos + struct.unpack_from("<H", d, pos + 0x2A)[0], pos + bc
        while i < end and d[i] != 0:
            op = d[i]
            if op == 0xF2:
                n = struct.unpack_from("<I", d, i + 1)[0]
                code += d[i + 5:i + 5 + n]
                i += 5 + n
            elif 1 <= op <= 0xDF:
                code += d[i + 1:i + 1 + op]
                i += 1 + op
            elif op == 0xE6:
                n = d[i + 1]
                i += 2 + n + (4 if 0x41 <= d[i + 2 + n + 2] <= 0x5A else 5)
            else:
                break
        pos += bc
    return code


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    cases = [("$1000--$FFFF", "ffef", "Installer's bPreventBoot--$FFFF is the XOR"),
             ("'A'--'a'", "2000", "SCSI Driver Mgmt's 'A'--'a' is $20"),
             ("$F0F0--$0FF0", "00ff", "a general XOR"),
             ("5- -3", "0800", "minus a negative, spaced, is still subtraction"),
             ("5-(-3)", "0800", "minus a parenthesised negative is still subtraction")]
    with tempfile.TemporaryDirectory(prefix="asm127-") as tmp:
        body = "".join(f"\t\tdc.w\t{e}\n" for e, _, _ in cases)
        src = os.path.join(tmp, "t.aii")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write("\t\tMACHINE\tM65816\nMain\t\tPROC\tEXPORT\n" + body + "\t\tENDP\n\t\tEND\n")
        r = subprocess.run([asm, "t.aii", "-o", "t.obj"], cwd=tmp, capture_output=True, text=True, timeout=60)
        obj = os.path.join(tmp, "t.obj")
        code = code_of(open(obj, "rb").read()) if r.returncode == 0 and os.path.exists(obj) else b""
        if not code:
            print("FAIL: did not assemble: " + (r.stderr + r.stdout).strip()[-300:])
            return 1
        for k, (e, want, label) in enumerate(cases):
            got = code[2 * k:2 * k + 2].hex()
            check(f"{label}: dc.w {e}", got == want, f"want {want} got {got}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
