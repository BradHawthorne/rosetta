#!/usr/bin/env python3
"""A backslash in a character constant is a character, not an escape.  Ledger ASM-128.

A.U.G/Installer/Installer.Equates:474   ScriptHelpEnd  equ '\\'  ; Designates end of ScriptHelp field
A.U.G/Installer/Main.asm:2684           cmp #ScriptHelpEnd

Apple's Installer (Disk_1 INSTALLER, segment Main) has `C9 5C 5C`: two backslash characters,
$5C5C.  asmiigs read `\\` as a C escape for one backslash and emitted `C9 5C 00`.  AsmIIGS has
no escapes in quoted text: strings already kept `\\H`, `\\N` menu codes as written, and a lone
`'\\'` was special-cased to $5C.  Only character constants in expressions applied `\\n`, `\\t`,
`\\0`, `\\\\` and `\\'`.

Checks: `'\\\\'` is $5C5C (and through an EQU); `'\\'` is $5C; `'\\n'` is $5C6E, not $0A.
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
    bs = "\\"
    cases = [(f"'{bs}{bs}'", "5c5c", "Installer's ScriptHelpEnd literal is two backslashes"),
             ("ScriptHelpEnd", "5c5c", "and through its EQU"),
             (f"'{bs}'", "5c00", "a lone backslash is $5C"),
             # ASM-153: a two-character dc.w literal is its characters in reading order
             (f"'{bs}n'", "5c6e", "backslash-n is two characters, 5C 6E")]
    with tempfile.TemporaryDirectory(prefix="asm128-") as tmp:
        body = "".join(f"\t\tdc.w\t{e}\n" for e, _, _ in cases)
        with open(os.path.join(tmp, "t.aii"), "w", encoding="ascii", newline="\n") as fh:
            fh.write(f"\t\tMACHINE\tM65816\nScriptHelpEnd\tequ\t'{bs}{bs}'\n"
                     "Main\t\tPROC\tEXPORT\n" + body + "\t\tENDP\n\t\tEND\n")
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
