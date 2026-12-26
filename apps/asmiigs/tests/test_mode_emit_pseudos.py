#!/usr/bin/env python3
"""The SEP/REP pseudo-instructions emit their bytes and set the width.  Ledger ASM-89.

asmiigs accepts a family of pseudo-instructions that stand for a SEP or REP:
LONGMX/SHORTMX (ORCA's M16.Util2 spellings), LONGAX/SHORTAX, LONGM/SHORTM,
DATA8/DATA16, MEM8/MEM16, IND8/IND16, and ORCA's `short m`/`short mx`.
(`long` is not here: an earlier table row makes it the four-byte data
directive, DC.L, so ORCA's `long mx` row is never reached.)  Their
only emitting bodies were in `dir_disabled.c`, which is entirely `#if 0` (the
ASM-24 trap).  The live handler advanced the location counter by two and
emitted nothing, so every label after one was two bytes past its code, and
the width was never changed.

Apple's SCSI Driver Mgmt (GS.OS/Drivers/SCSI.Drivers) uses `longmx` without
including the M16.Util2 that defines it as a macro:

        longmx      ; rep #%00110000 / longa on / longi on
        rts

asmiigs assembled no REP, and every routine after it stayed 8-bit (an
earlier `short` macro had set `longa off`): `lda #@read_part` came out as
`A9 45` with a one-byte relocation instead of `A9 45 00`.

The assertions, for each pseudo, on `<pseudo> / lda #1 / ldx #1 / L: rts`
assembled from the opposite width:
  * the object starts with the pseudo's SEP/REP byte pair;
  * `lda #1` and `ldx #1` have the width the pseudo sets;
  * the label L is at the offset of its rts in the bytes (no phantom bytes).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# (spelling, opcode, mask, m16 after, x16 after)
CASES = [
    ("longmx", 0xC2, 0x30, True, True),
    ("shortmx", 0xE2, 0x30, False, False),
    ("longax", 0xC2, 0x30, True, True),
    ("shortax", 0xE2, 0x30, False, False),
    ("longm", 0xC2, 0x20, True, None),
    ("shortm", 0xE2, 0x20, False, None),
    ("data16", 0xC2, 0x30, True, True),
    ("data8", 0xE2, 0x30, False, False),
    ("mem16", 0xC2, 0x20, True, None),
    ("mem8", 0xE2, 0x20, False, None),
    ("ind16", 0xC2, 0x10, None, True),
    ("ind8", 0xE2, 0x10, None, False),
    ("short\tmx", 0xE2, 0x30, False, False),
    ("short\tx", 0xE2, 0x10, None, False),
]


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120, errors="replace")


def code_bytes(omf):
    """The Code segment's emitted bytes (corpus_roundtrip.segment_code)."""
    from corpus_roundtrip import segment_code
    for name, data in segment_code(omf) or []:
        if name.strip().lower().startswith("code"):
            return bytes(data)
    segs = segment_code(omf) or []
    return bytes(segs[-1][1]) if segs else b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"))
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm89_") as td:
        for spelling, opc, mask, m16, x16 in CASES:
            # Start from the opposite width so a missing width change shows.
            start_a = "OFF" if m16 else "ON"
            start_i = "OFF" if x16 else "ON"
            src = ("\t\tMACHINE\tM65816\n\t\tLONGA\t%s\n\t\tLONGI\t%s\n"
                   "Code\t\tPROC\tEXPORT\n\t\t%s\n\t\tlda\t#1\n\t\tldx\t#1\n"
                   "L\t\trts\n\t\tEXPORT\tL\n\t\tENDP\n\t\tEND\n") % (start_a, start_i, spelling)
            s, o, l = (os.path.join(td, "t" + x) for x in (".s", ".omf", ".lst"))
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = run([a.asmiigs, s, "-o", o, "-l", l])
            name = spelling.replace("\t", " ")
            if r.returncode:
                fails.append("%s: assemble failed: %s" % (name, (r.stdout + r.stderr).strip()[-200:]))
                continue
            ma = (m16 if m16 is not None else start_a == "ON")
            xa = (x16 if x16 is not None else start_i == "ON")
            want = bytes([opc, mask, 0xA9, 0x01] + ([0x00] if ma else []) +
                         [0xA2, 0x01] + ([0x00] if xa else []) + [0x60])
            got = code_bytes(o)
            if got != want:
                fails.append("%s: bytes %s, want %s" % (name, got.hex(" "), want.hex(" ")))
            lst = open(l, encoding="latin-1").read()
            m = re.search(r"^\s*\d+\s+([0-9A-F]{6})\s+60\s+L\s", lst, re.M)
            if not m or int(m.group(1), 16) != len(want) - 1:
                fails.append("%s: label L at %s, its rts is byte %d" %
                             (name, m.group(1) if m else "?", len(want) - 1))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: %d SEP/REP pseudo spellings emit their bytes and set the width" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
