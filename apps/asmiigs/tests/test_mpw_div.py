#!/usr/bin/env python3
"""MPW word operator DIV is integer division, same precedence as / and MOD.  Ledger ASM-252.

Apple's MPW 3.0 Assembler Reference (1988), Chapter 2 "Coding Conventions", printed
pages 18-20 (Table 2-2): DIV is Division, MOD is Modulus division, grouped with
multiplication and / (division), above + and -. Integer terms are 32-bit signed.
"The multicharacter operators DIV, MOD, AND, OR, XOR, and NOT must be separated
from identifiers by at least one space."

asmiigs implements bare MOD in parse_factor (expressions.c, ASM-24 / ASM-184) but
does not match DIV. An unrecognised word in operator position ends the expression
after the left operand and passes that operand through with no diagnostic
(EXPRESSIONS.md section 4.5, the same shape as ROSETTA_WORD_OP_MOD=0).

That is the IIeBlocks/reloc.aii byte at offset 19: `ldx #FullPages div 256` with
P8Size=17128 and LogonSize=18052. FullPages is 35072 ($8900); MPW DIV 256 is $89,
the shipped Apple //e Boot Blocks Reloc immediate (gsos601 tests/netboot_static.py).
asmiigs ignores DIV, so ldx #FullPages in 8-bit mode stores $00. Replacing `div`
with `/` already builds the shipped Reloc. assembler.c / expressions.c are not
changed here; the fix is queued for the owner.

usage: test_mpw_div.py --asmiigs PATH
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


SRC = "\n".join([
    "\t\tMACHINE\tM65C02",
    "\t\tLONGA\tOFF",
    "\t\tLONGI\tOFF",
    "Val\t\tEQU\t35072",          # $8900 = FullPages for Disk 7 P8+BootLog8
    "T\t\tPROC\tORG $800",
    "\t\tLDX\t#Val div 256",
    "\t\tLDX\t#(Val div 256)",
    "\t\tLDX\t#Val/256",
    "\t\tLDX\t#Val DIV 256",
    "\t\tDC.W\tVal div 256",
    "\t\tDC.W\tVal/256",
    "\t\tDC.W\tVal mod 256",
    "P8Size\t\tEQU\t17128",
    "LogonSize\tEQU\t18052",
    "TotalSize\tEQU\tP8Size+LogonSize",
    "LastPage\tEQU\tTotalSize mod 256",
    "FullPages\tEQU\tTotalSize-LastPage",
    "\t\tLDX\t#FullPages div 256",
    "\t\tENDP",
    "\t\tEND",
    "",
])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-mpw-div-") as tmp:
        src = os.path.join(tmp, "div.aii")
        obj = os.path.join(tmp, "div.o")
        raw = os.path.join(tmp, "div.bin")
        open(src, "w", encoding="ascii", newline="\n").write(SRC)
        r1 = subprocess.run([a.asmiigs, src, "-o", obj],
                            capture_output=True, text=True, cwd=tmp)
        check("assembles (OMF)", r1.returncode == 0, (r1.stdout + r1.stderr).strip()[-200:])
        r2 = subprocess.run([a.asmiigs, src, "-o", raw, "--format", "bin"],
                            capture_output=True, text=True, cwd=tmp)
        check("assembles (bin)", r2.returncode == 0, (r2.stdout + r2.stderr).strip()[-200:])
        body = open(raw, "rb").read() if os.path.isfile(raw) else b""
        print(f"   binary {len(body)} bytes: {body.hex(' ')}")
        # 4x LDX #imm8 (A2 nn) then 3x DC.W then 1x LDX #imm8
        def imm(i):
            return body[i + 1] if len(body) > i + 1 and body[i] == 0xA2 else None

        want = 0x89
        check("ldx #Val div 256 is $89 (MPW integer division of $8900 by 256)",
              imm(0) == want, f"got ${imm(0):02X}" if imm(0) is not None else f"bytes {body[:2].hex()}")
        check("ldx #(Val div 256) is $89",
              imm(2) == want, f"got ${imm(2):02X}" if imm(2) is not None else "missing")
        check("ldx #Val/256 is $89 (solidus already works)",
              imm(4) == want, f"got ${imm(4):02X}" if imm(4) is not None else "missing")
        check("ldx #Val DIV 256 is $89 (case-insensitive, as MOD is)",
              imm(6) == want, f"got ${imm(6):02X}" if imm(6) is not None else "missing")
        # words start at offset 8
        def word(off):
            return body[off:off + 2] if len(body) >= off + 2 else b""
        check("dc.w Val div 256 is $0089 little-endian (89 00)",
              word(8) == b"\x89\x00", word(8).hex(" "))
        check("dc.w Val/256 is 89 00",
              word(10) == b"\x89\x00", word(10).hex(" "))
        check("dc.w Val mod 256 is 00 00 (MOD already works; 35072 is a whole page count)",
              word(12) == b"\x00\x00", word(12).hex(" "))
        check("ldx #FullPages div 256 (reloc.aii:46 with Disk 7 sizes) is $89",
              imm(14) == want, f"got ${imm(14):02X}" if imm(14) is not None else f"tail {body[14:16].hex()}")
        # diagnostic: if DIV is dropped, ldx #Val stores the low byte of $8900 = $00
        if imm(0) == 0x00:
            print("   note: $00 is the low byte of Val itself ($8900); DIV was dropped and the")
            print("   left operand passed through, the same shape as an unimplemented MOD.")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
