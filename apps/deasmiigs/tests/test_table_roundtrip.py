#!/usr/bin/env python3
"""A pointer table of four-byte fields, a bank word stored in data, and a
short-indexed operand: each is named from the record the object carries.
Ledger DSM-84, DSM-80 (in data) and DSM-83.

DSM-84.  The address-table emitter handled a four-byte field only when it was
INTERSEGMENT (DSM-69); a same-segment `cRELOC size=4` fell through to two `DW`
lines and lost its record.  382 of the corpus's 1851 missing sites were these
-- the largest single class -- every one a `DL label` in a pointer table.

DSM-80, in data.  `DC I2'^Label'` -- the bank word of an address stored in a
table -- is a `shift=-16` cRELOC whose field holds the unshifted offset, like
`pea ^Label`'s.  Swallowed by a `DB` run it came back as a plain byte pair;
the spelling is `DW ^Label`.

DSM-83.  DSM-50 measured a label LOOKUP on a short-indexed operand's VALUE and
rejected it.  This is different: the `cRELOC` that STARTS at the operand names
the target itself, exactly as DSM-52 does for tables and DSM-81 for immediates.

Asserted on the records and the bytes: the cRELOC set of the PROC must come
back unchanged, shift included, and the bytes must not move.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
SEGA     PROC
         CLC
         XCE
         REP  #$30
         LONGA ON
         LONGI ON
         LDA  tbl,X
         STA  tbl,Y
         RTL
tbl      DL   c0
         DL   c1
         DL   c2
         DW   ^c0
         DW   c0
c0       RTL
c1       NOP
         RTL
c2       NOP
         NOP
         RTL
         ENDP
"""

RELOC_RE = re.compile(r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+val=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r"^  segment (\d+) .*name=\"([^\"]*)\"")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def relocs(dumpiigs, path, segname):
    out, cur = [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            continue
        if cur != segname:
            continue
        m = RELOC_RE.search(line)
        if m:
            out.append((int(m.group(1)), int(m.group(2)), int(m.group(3), 16), int(m.group(4), 16)))
    return sorted(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "tb.s")
        omf = os.path.join(td, "tb.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ra = relocs(args.dumpiigs, omf, "SEGA")
        four = [x for x in ra if x[0] == 4]
        bank = [x for x in ra if x[1] == -16]
        two = [x for x in ra if x[0] == 2 and x[1] == 0]
        if len(four) != 3 or len(bank) != 1 or len(two) != 3:
            print("FAIL: the fixture should carry three size-4, one shift=-16 and three "
                  "plain size-2 cRELOC in SEGA, got %r -- it no longer exercises "
                  "DSM-84/80/83" % (ra,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        rb = relocs(args.dumpiigs, rt, "SEGA")
        if rb != ra:
            fails.append("SEGA's cRELOC records changed across the round trip\n"
                         "    original    %r\n    reassembled %r" % (ra, rb))
            lost = [x for x in ra if x not in rb]
            for x in lost:
                if x[0] == 4:
                    fails.append("  a four-byte field at $%04X lost its record (DSM-84)" % x[2])
                elif x[1] == -16:
                    fails.append("  the bank word at $%04X lost its shift (DSM-80 in data)" % x[2])
                elif x[2] in (0x06, 0x09):
                    fails.append("  the indexed operand at $%04X lost its record (DSM-83)" % x[2])
        ca = segment_code(omf); cb = segment_code(rt)
        sa = next((d for n, d in ca if n == "SEGA"), None) if ca else None
        sb = next((d for n, d in cb if n == "SEGA"), None) if cb else None
        if sa is None or sb is None:
            fails.append("SEGA not found in one of the objects")
        elif sa != sb:
            fails.append("SEGA's code bytes changed\n    original    %s\n    reassembled %s"
                         % (sa.hex(), sb.hex()))
        if fails:
            text = open(out, encoding="utf-8", errors="replace").read()
            for line in text.splitlines():
                l = line.lower()
                if " dl " in l or " dw " in l or " db " in l or "tbl" in l or ",x" in l or ",y" in l:
                    print("    " + line.rstrip())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: four-byte pointer fields, a stored bank word and short-indexed operands "
          "all round-trip from their records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
