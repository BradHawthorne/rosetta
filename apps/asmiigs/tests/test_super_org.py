#!/usr/bin/env python3
"""A SUPER record packs only relocations whose field holds the value.  Ledger ASM-91.

A SUPER RELOC2/RELOC3 record lists patch offsets and nothing else: the
reader takes each relocation's value from the bytes at its offset.  The
object writer packed every size-2 (or size-3) shift-0 record into one as soon
as a segment had eight, without checking that the field held the value.  In
an ORG'd segment it does not: the value is ORG-relative and the field
ORG-absolute (docs/design/OMF_ADDRESS_CONVENTIONS.md).  GQuit's `seg_gldr`
(ORG $6800) wrote `sta >save_mslot` as a SUPER RELOC3 site whose field is
$007CD0, so every reader -- linkiigs, deasmiigs, the System Loader -- saw a
target of $7CD0, past the segment's end, instead of $14D0.

Checks (synthetic):
  - an ORG $6800 segment with nine `sta flag` and nine `sta >flag`: no SUPER
    record, and every cRELOC's value is flag's offset in the segment ($0040);
  - a relocatable segment with nine `sta rflag` still packs them into a SUPER
    RELOC2 (the writer keeps compressing where the field holds the value).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\n"
       "Lo\t\tPROC\tEXPORT,ORG $6800\n"
       + "\t\tsta\tflag\n" * 9 + "\t\tsta\t>flag\n" * 9 +
       "\t\trts\nflag\t\tdc.w\t0\n\t\tENDP\n"
       "Rel\t\tPROC\tEXPORT\n"
       + "\t\tsta\trflag\n" * 9 +
       "\t\trts\nrflag\t\tdc.w\t0\n\t\tENDP\n\t\tEND\n")
FLAG_OFF = 9 * 3 + 9 * 4 + 1

SEG_RE = re.compile(r'^\s+segment (\d+) .*name="([^"]*)"')
CREL_RE = re.compile(r'cRELOC\s+size=(\d) shift=(-?\d+) off=\$([0-9A-F]+) val=\$([0-9A-F]+)')
SUPER_RE = re.compile(r'super_type=\$([0-9A-F]{2})')


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm91_") as td:
        s, o = os.path.join(td, "t.s"), os.path.join(td, "t.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([a.asmiigs, s, "-o", o], capture_output=True, text=True, errors="replace")
        if r.returncode:
            print("FAIL: source did not assemble\n" + (r.stderr or r.stdout)[-400:])
            return 1
        text = subprocess.run([a.dumpiigs, o], capture_output=True, text=True,
                              errors="replace").stdout
        seg, crel, sup = None, {}, {}
        for line in text.splitlines():
            m = SEG_RE.match(line)
            if m:
                seg = m.group(2)
                crel[seg], sup[seg] = [], []
                continue
            m = CREL_RE.search(line)
            if m and seg:
                crel[seg].append((int(m.group(1)), int(m.group(2)), int(m.group(3), 16),
                                  int(m.group(4), 16)))
                continue
            m = SUPER_RE.search(line)
            if m and seg:
                sup[seg].append(int(m.group(1), 16))
        lo, rel = crel.get("Lo", []), crel.get("Rel", [])
        if sup.get("Lo"):
            fails.append("ORG'd segment packs a SUPER record (type %r)" % sup["Lo"])
        if len(lo) != 18:
            fails.append("ORG'd segment has %d cRELOC records, want 18" % len(lo))
        bad = [x for x in lo if x[3] != FLAG_OFF]
        if bad:
            fails.append("ORG'd segment values not $%04X: %r" % (FLAG_OFF, bad[:4]))
        if 0x00 not in sup.get("Rel", []):
            fails.append("relocatable segment no longer packs its records in a SUPER RELOC2")
        if rel:
            fails.append("relocatable segment has %d stray cRELOC records" % len(rel))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: SUPER packs only records whose field holds the value")
    return 0


if __name__ == "__main__":
    sys.exit(main())
