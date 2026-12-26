#!/usr/bin/env python3
"""The table behind `jmp (table,X)` is data, in every segment.  Ledger DSM-79.

The jump-table resolver found these tables and used them for labels and for
tracing their targets, but nothing ever said the table BYTES are data: the
gap-recovery pass then decoded the entries as instructions (a BRK inside them
counted as the terminal it requires), and code wins over data at output.
`QD/shifts` emitted its 16-entry table as `sty $00,X / bcc / phb / brk #$85
...` and lost all 16 relocations -- unseen until TST-15, because they are
SUPER-packed.  The resolver also read the dispatch operand as a FLAT address,
so a table at $0005 of the third segment was resolved inside the first (the
two address spaces of DSM-31), and it counted entries until a target byte
happened to be $00 or $FF -- which ran a 3-entry table at the end of a
13-byte segment into the next segment's first two bytes (`QD/text`).

The fix marks the table bytes as data before the gap pass and clears the code
bit, rebases the table and its entries to the dispatch's segment, and bounds
the table by its relocation records and by the segment's end.

Two PROCs, so the second's table sits at a flat address that is NOT its
segment-relative one.  Asserted: every cRELOC of both segments comes back
(the table entries are relocations), the code bytes are unchanged, and the
emitted source carries the tables as `DW` lines.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

# In SEGA the table decodes as `phd / brk #$0C / brk #$0E`: a gap with a
# terminal in it, which is exactly what the gap pass used to accept as code.
SRC = """         MACHINE 65816
SEGA     PROC
         LDX  $42
         JMP  (tbl,X)
tbl      DW   c0
         DW   c1
         DW   c2
c0       RTS
c1       NOP
         RTS
c2       BRK
         RTS
         ENDP
SEGB     PROC
         LDX  $42
         JMP  (tb2,X)
tb2      DW   d0
         DW   d1
d0       RTS
d1       BRK
         BRK
         RTS
         ENDP
"""

RELOC_RE = re.compile(r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+val=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r"^  segment (\d+) .*name=\"([^\"]*)\"")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def relocs(dumpiigs, path):
    """{segment name: sorted cRELOC tuples}"""
    out, cur = {}, None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            out.setdefault(cur, [])
            continue
        m = RELOC_RE.search(line)
        if m and cur is not None:
            out[cur].append((int(m.group(1)), int(m.group(2)), int(m.group(3), 16), int(m.group(4), 16)))
    return {k: sorted(v) for k, v in out.items()}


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
        s = os.path.join(td, "jt.s")
        omf = os.path.join(td, "jt.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ra = relocs(args.dumpiigs, omf)
        if len(ra.get("SEGA", [])) != 4 or len(ra.get("SEGB", [])) != 3:
            print("FAIL: the fixture should carry four cRELOC in SEGA (the operand and "
                  "three entries) and three in SEGB, got %r -- it no longer exercises "
                  "DSM-79" % (ra,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        rb = relocs(args.dumpiigs, rt)
        for seg in ("SEGA", "SEGB"):
            if rb.get(seg, []) != ra[seg]:
                fails.append("%s's cRELOC records changed across the round trip -- the "
                             "table entries did not come back as relocated words "
                             "(DSM-79)\n    original    %r\n    reassembled %r"
                             % (seg, ra[seg], rb.get(seg, [])))
        ca = segment_code(omf); cb = segment_code(rt)
        for (na, da), (nb, db) in zip(ca or [], cb or []):
            if na in ("SEGA", "SEGB") and da != db:
                fails.append("%s's code bytes changed\n    original    %s\n    reassembled %s"
                             % (na, da.hex(), db.hex()))
        text = open(out, encoding="utf-8", errors="replace").read()
        ndw = len(re.findall(r"^\s+DW\s", text, re.M))
        if ndw < 5:
            fails.append("only %d `DW` lines in the emitted source; the two tables "
                         "hold five entries, so at least one was emitted as code" % ndw)
        if fails:
            for line in text.splitlines():
                l = line.lower()
                if "jmp" in l or " dw " in l or "brk" in l or "phd" in l:
                    print("    " + line.rstrip())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: jump tables behind `jmp (table,X)` round-trip as relocated data in "
          "every segment")
    return 0


if __name__ == "__main__":
    sys.exit(main())
