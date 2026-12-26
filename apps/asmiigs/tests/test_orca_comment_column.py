#!/usr/bin/env python3
"""ORCA/M decides operand vs comment by column.  Ledger ASM-215.

ORCA/M User's Manual p. 25: the operand "can start in any column before column
forty"; comments "normally start in column forty-one".  Asm65816 2.1.0 Forml.asm
SOPRF: after the op code's blanks, text at or past the comment column (CMTCOL,
0-based 40) with two or more blanks before it is the comment ("apply 40 char
rule"); with one blank it is still the operand ("apply 1 char rule").  A TAB
moves to the next stop of the ASM65816 tab line (shipped SysTabs, language 3:
columns 10, 16, 41, then every 8).  FAsmb.asm `NP1<TAB>PRINT<TAB><TAB>else ...`
puts `else` in column 41: PRINT has no operand (shipped DC H'80',H'01 20').
asmiigs counted tabs instead and passed `else` to the macro; with blanks only it
took any text after the op code as the operand.

Checked: the bytes the probe macro emits (80 = no operand, 01 = operand).
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

MACRO = ("         macro\n&l       pr    &a\n         aif   \"&a\"=\"\",.n\n"
         "         dc    h'01'\n         mexit\n.n\n         dc    h'80'\n         mend\n")

LONG = "verylonglabelname_abcdefghijklmnopq"   # 35 characters: `pr` at 0-based 36, x at 40
assert len(LONG) == 35

# (name, line, expected byte)
CASES = [
    ("TAB TAB to column 41 is a comment (FAsmb NP1 PRINT)", "NP1\tpr\t\telse print 3 blank lines", "80"),
    ("blanks to column 41 is a comment", "         pr" + " " * 29 + "else", "80"),
    ("operand at column 16 (blanks)", "         pr    else", "01"),
    ("operand at column 16 (one TAB)", "\tpr\telse", "01"),
    ("two blanks before column 41 after a long label: comment", LONG + " pr  x", "80"),
    ("one blank at column 41 is the operand (1 char rule)", LONG + "  pr x", "01"),
    ("no text after the op code", "         pr", "80"),
]


def code_bytes(omf: str, seg: str = "main") -> bytes:
    d = open(omf, "rb").read()
    off = 0
    while off + 48 <= len(d):
        bc, = struct.unpack_from("<I", d, off)
        if bc == 0:
            break
        b = d[off:off + bc]
        lablen = b[13]
        dn, dd = struct.unpack_from("<HH", b, 0x28)
        p = dn + 10
        name = b[p + 1:p + 1 + b[p]].decode("latin1") if lablen == 0 else b[p:p + lablen].decode("latin1").rstrip()
        if name == seg:
            out, p = b"", dd
            while p < bc and b[p] != 0:
                op = b[p]
                p += 1
                if op <= 0xDF:
                    out += b[p:p + op]
                    p += op
                elif op == 0xF2:
                    n, = struct.unpack_from("<I", b, p)
                    out += b[p + 4:p + 4 + n]
                    p += 4 + n
                elif op in (0xE6, 0xEF):   # GLOBAL / LOCAL: label, length 2, type, private
                    p += (1 + b[p] if lablen == 0 else lablen) + 4
                else:
                    break
            return out
        off += bc
    return b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0
    with tempfile.TemporaryDirectory() as tmp:
        for i, (name, line, want) in enumerate(CASES):
            src = os.path.join(tmp, "c%d.asm" % i)
            omf = os.path.join(tmp, "c%d.omf" % i)
            with open(src, "w", newline="\n") as f:
                f.write(MACRO + "main     start\n" + line + "\n         end\n")
            r = subprocess.run([a.asmiigs, "--dialect-orca", src, "-o", omf], capture_output=True,
                               text=True, errors="replace", timeout=60)
            got = code_bytes(omf).hex().upper() if r.returncode == 0 and os.path.exists(omf) else None
            ok = got == want
            fails += not ok
            print("%s  %s: got %s want %s%s" % ("PASS" if ok else "FAIL", name, got, want,
                                             "" if r.returncode == 0 else " (rc %d: %s)" % (
                                                 r.returncode, (r.stdout + r.stderr).strip()[:200])))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())