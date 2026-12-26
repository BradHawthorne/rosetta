#!/usr/bin/env python3
"""A string longer than a word in `dc.w` is its characters, in order.  Ledger ASM-126.

A.U.G/Installer/Main.asm:2797 (under `String AsIs`):

    Pathname    dc.w PathnameEnd-Pathname-1,'9:SCRIPTS:'
    PathnameEnd

Apple's Installer (Disk_1 INSTALLER, segment Main) holds `0B 00 39 3A 53 43 52 49 50 54 53 3A`:
the count word, then the ten characters.  asmiigs evaluated the literal as a packed numeric
constant and kept its low word (`3A 53`), so the field was 4 bytes, the count read 3, and every
later address in Main sat 8 bytes low (Custom, StartUp, Standard, BuildList and Install all
reference Main's data).

Only that case is measured: an even-length string in AsIs mode, or one beside another operand.
An odd length (the padding is not measured) and a lone string under STRING PASCAL/C/GS (the
framing in a word field is not measured) are refused, naming the case.  A one-character
string keeps its numeric meaning; a two-character one is its characters in reading order
(ASM-153: Apple's GS.OS has the Loader's `dc.w 'GB'` as 47 42).

Checks: the Installer line assembles to Apple's 12 bytes; a comma inside the literal does not
split it; `dc.w 'AB'` is 41 42 (ASM-153); `dc.w 'ABC'` and a lone `dc.w 'ABCD'` under STRING PASCAL
are refused.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

HEAD = "\t\tMACHINE\tM65816\n\t\tSTRING\tASIS\n"
failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def code_of(d: bytes) -> bytes:
    """The LCONST/CONST bytes of every segment, concatenated (an object can open with an empty one)."""
    code, pos = b"", 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        code += seg_code(d, pos + struct.unpack_from("<H", d, pos + 0x2A)[0], pos + bc)
        pos += bc
    return code


def seg_code(d: bytes, i: int, bc: int) -> bytes:
    code = b""
    while i < bc and d[i] != 0:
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
    return code


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    with tempfile.TemporaryDirectory(prefix="asm126-") as tmp:
        def build(body):
            src, obj = os.path.join(tmp, "t.aii"), os.path.join(tmp, "t.obj")
            if os.path.exists(obj):
                os.remove(obj)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(HEAD + "Main\t\tPROC\tEXPORT\n" + body + "\t\tENDP\n\t\tEND\n")
            r = subprocess.run([asm, "t.aii", "-o", "t.obj"], cwd=tmp, capture_output=True,
                               text=True, timeout=60)
            code = code_of(open(obj, "rb").read()) if r.returncode == 0 and os.path.exists(obj) else None
            return r, code

        r, code = build("Pathname\tdc.w\tPathnameEnd-Pathname-1,'9:SCRIPTS:'\nPathnameEnd\n")
        want = bytes.fromhex("0b00") + b"9:SCRIPTS:"
        check("Installer's Pathname is Apple's 12 bytes", code == want,
              f"got {code.hex(' ') if code else (r.stderr + r.stdout).strip()[-200:]}")
        r, code = build("\t\tdc.w\t'Ab, cd'\n")
        check("a comma inside the literal does not split it", code == b"Ab, cd",
              f"got {code.hex(' ') if code else (r.stderr + r.stdout).strip()[-200:]}")
        r, code = build("\t\tdc.w\t'AB'\n")
        check("a two-character literal is its characters (ASM-153)", code == bytes.fromhex("4142"),
              f"got {code.hex(' ') if code else (r.stderr + r.stdout).strip()[-200:]}")
        r, _ = build("\t\tdc.w\t'ABC'\n")
        msg = (r.stderr + r.stdout)
        check("an odd-length literal is refused, naming dc.w", r.returncode != 0 and "dc.w" in msg.lower(),
              f"rc={r.returncode} {msg.strip()[-200:]}")
        r, _ = build("\t\tSTRING\tPASCAL\n\t\tdc.w\t'ABCD'\n")
        msg = (r.stderr + r.stdout)
        check("a lone literal under STRING PASCAL is refused, naming dc.w",
              r.returncode != 0 and "dc.w" in msg.lower(), f"rc={r.returncode} {msg.strip()[-200:]}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
