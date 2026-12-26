#!/usr/bin/env python3
"""A PROC `org` operand that starts with a number is still an expression.  Ledger ASM-160.

ASM-78 evaluates `PROC ORG name` through the expression engine, but an operand
starting with `$` or a digit was read with strtoul, which stops at the first
character that is not a digit: `org $1000-hl` gave ORG $1000 and dropped `-hl`.
ASM-159 found the form beside `org borg-hl` (GS.OS's headers sit `hl` below
their code).  A number that is the whole operand still reads directly, and
`,skip` after it is unchanged.

Checks (hl equ $30): segments A..F get
  A  org $1000-hl         $FD0
  B  org $1000+2*hl       $1060
  C  org 4096-hl          $FD0
  D  org $1000            $1000
  E  org $1000-hl  ; c    $FD0 (a comment after the value)
  F  org borg-hl          $A250 (borg equ $A280; unchanged)
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
CASES = [("A", "org $1000-hl", 0xFD0), ("B", "org $1000+2*hl", 0x1060),
         ("C", "org 4096-hl", 0xFD0), ("D", "org $1000", 0x1000),
         ("E", "org $1000-hl" + T + "; c", 0xFD0), ("F", "org borg-hl", 0xA250)]
SRC = "\n".join([T + T + "MACHINE" + T + "M65816", "hl" + T + T + "equ" + T + "$30",
                 "borg" + T + T + "equ" + T + "$A280"]
                + [ln for name, op, _ in CASES
                   for ln in (name + T + T + "PROC" + T + op, T + T + "nop", T + T + "ENDP")]
                + [T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def orgs(data: bytes) -> dict[str, int]:
    out, pos = {}, 0
    while pos + 0x2C <= len(data):
        bc = struct.unpack_from("<I", data, pos)[0]
        if bc < 0x2C or bc > len(data) - pos:
            break
        org = struct.unpack_from("<I", data, pos + 0x18)[0]
        dn = struct.unpack_from("<H", data, pos + 0x28)[0]
        n = data[pos + dn + 10]
        out[data[pos + dn + 11:pos + dn + 11 + n].decode("latin-1")] = org
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-orgnum-") as tmp:
        cwd = Path(tmp)
        (cwd / "o.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs), "o.aii", "-o", "o.o"], cwd=cwd,
                           capture_output=True, text=True)
        check("o.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        got = orgs((cwd / "o.o").read_bytes()) if (cwd / "o.o").is_file() else {}
        for name, op, want in CASES:
            check(f"{name} `{op.split(T)[0]}` is ORG ${want:X}", got.get(name) == want,
                  hex(got.get(name, -1)))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
