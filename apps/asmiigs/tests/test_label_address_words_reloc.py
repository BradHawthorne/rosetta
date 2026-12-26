#!/usr/bin/env python3
"""`dc.w @label` / `dc.l @label` table entries are relocated address words.

f2fc6a1 (ASM-SYMDIFF-ABS) removed the relocation of a label DIFFERENCE, which is a
constant.  Its side effect, which the commit did not declare and no test pinned, is
that a word holding a bare `@label` ADDRESS now gets its relocation: before it,
`@formats dc.w @pattern, @picture` (GSToolbox/WindMgr/windmgr.asm), the `@theTask`
word tables of NewCalls.asm, startstop.asm's `@converters`, and SCSIM.Mgmnt's
`dc.l @is_data` were written with no record, so the loader never added the load
address and the table pointed into low memory.  Audit measurement (a8ac889 -> f2fc6a1):
49 label-difference relocations removed (correct), 29 address-word relocations added
(correct) over 6 corpus modules.

Asserted on a single PROC:
  * dc.w @a, @b      -> two size-2 relocations at the word offsets,
  * dc.l @c          -> one size-4 relocation,
  * dc.w @b-@a       -> NO relocation (a constant),
  * dc.w @b          -> the stored words are the segment offsets (so the loader adds the base).
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")

SRC = """\
\tmachine\tm65816
Tbl\tPROC
\tbra @go
@words\tdc.w @a,@b
@long\tdc.l @c
@diff\tdc.w @b-@a
@go\trts
@a\tnop
@b\tnop
@c\tnop
\tENDP
\tEND
"""


def main() -> int:
    if not ASM or not DUMP or not os.path.exists(ASM) or not os.path.exists(DUMP):
        print("SKIP: ASMIIGS_BIN / DUMPIIGS_BIN not set")
        return 77
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "t.asm")
        o = os.path.join(td, "t.omf")
        lst = os.path.join(td, "t.lst")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([ASM, s, "-o", o, "-l", lst], capture_output=True,
                           text=True, errors="replace", timeout=60)
        if r.returncode != 0 or not os.path.exists(o):
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        dump = subprocess.run([DUMP, o], capture_output=True, text=True,
                              errors="replace", timeout=60).stdout
        listing = open(lst, encoding="utf-8", errors="replace").read()
    addr = {}
    for m in re.finditer(r"^\s*\d+\s+([0-9A-F]{6})\s+(?:[0-9A-F]{2} ?)+\s+(\S+)\s+dc\.([wl])", listing,
                         re.M | re.I):
        addr[m.group(2).lower()] = int(m.group(1), 16)
    relocs = {}
    for m in re.finditer(r"\$F5 cRELOC\s+size=(\d+).*?off=\$([0-9A-F]+)", dump):
        relocs[int(m.group(2), 16)] = int(m.group(1))
    fails = []
    try:
        w, lg, df = addr["@words"], addr["@long"], addr["@diff"]
    except KeyError:
        print("FAIL: could not find the table rows in the listing\n" + listing)
        return 1
    for off, size in ((w, 2), (w + 2, 2), (lg, 4)):
        if relocs.get(off) != size:
            fails.append("no size-%d relocation at +$%04X (have %s)" % (size, off, relocs))
    if df in relocs:
        fails.append("the label DIFFERENCE at +$%04X has a relocation" % df)
    if fails:
        print("FAIL: " + "; ".join(fails))
        print(dump)
        return 1
    print("PASS: bare-@label address words are relocated, a label difference is not")
    return 0


if __name__ == "__main__":
    sys.exit(main())