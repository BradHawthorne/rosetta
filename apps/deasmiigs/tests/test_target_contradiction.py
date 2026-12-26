#!/usr/bin/env python3
"""A relocation TARGET inside a decoded instruction contradicts the decode.
Ledger DSM-91.

DSM-70 checks a record's OWN bytes against the decode: an operand's opcode
sits exactly one byte before it, so a record whose preceding byte is not an
instruction start proves the decode wrong there.  The record's target is a
second fact the object states.  Something addresses that byte, so an
instruction can start there, or data can, but it cannot be the middle of an
instruction -- unless the reference is a store, which is self-modifying code
and the one case DSM-88 already guards with the same opcode list.

Nine of the sixteen corpus modules one site from perfect were this shape:
`Kidding`'s `cmp >YouveGotToBeKidding_L4,X` named its target, but the target
sat inside a mis-decoded instruction, so the name was an orphan equate and the
reference assembled without a record.

The fixture: `lda >Inner,X` (a real instruction; its record is consistent) and
a `jsr sub`, after which the flow tracer falls through into a table.  The
table's first three bytes are `$BF $00 $00`, which read as a four-byte
`lda >abs,X` in either width and swallow the first byte of `Inner`; the
table's last byte pairs with `sub`'s `rts` as `lsr $60,X` the same way.  Both
targets sit mid-instruction, so before DSM-91 neither got a label and both
references assembled to literals.  Asserted: the two cRELOC records come back
and the bytes are unchanged.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
         LONGA ON
         LONGI ON
SEGA     PROC
         LDA  >Inner,X
         JSR  sub
Table    DB   $BF,$00,$00
Inner    DW   $5678
sub      RTS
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
        s = os.path.join(td, "tc.s")
        omf = os.path.join(td, "tc.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ra = relocs(args.dumpiigs, omf, "SEGA")
        # lda >Inner,X: 4 bytes at 0, record at 1 size 3 -> Inner at 10.
        # jsr sub: 3 bytes at 4, record at 5 size 2 -> sub at 12.
        # The table's `$BF $00 $00` reads as a four-byte `lda >abs,X` in
        # either width, covering 7..10, so Inner (10) is mid-instruction; the
        # `$78 $56` that follows pairs `$56` with the rts as `lsr $60,X`,
        # covering 11..12, so sub (12) is too.
        want = [(2, 0, 5, 12), (3, 0, 1, 10)]
        if ra != want:
            print("FAIL: the fixture should carry a size-3 cRELOC at $0001 -> $000A and a "
                  "size-2 cRELOC at $0005 -> $000C, got %r -- it no longer exercises "
                  "DSM-91" % (ra,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        rb = relocs(args.dumpiigs, rt, "SEGA")
        if rb != ra:
            fails.append("the relocation records did not come back: their targets sit "
                         "inside instructions the tracer decoded out of the table, and a "
                         "target mid-instruction gets no label (DSM-91)\n"
                         "    original    %r\n    reassembled %r" % (ra, rb))
        ca = segment_code(omf); cb = segment_code(rt)
        sa = next((d for n, d in ca if n == "SEGA"), None) if ca else None
        sb = next((d for n, d in cb if n == "SEGA"), None) if cb else None
        if sa is None or sb is None or sa != sb:
            fails.append("SEGA's code bytes changed")
        if fails:
            for line in text.splitlines():
                if line.strip() and not line.lstrip().startswith(";"):
                    print("    " + line.rstrip())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a relocation target inside a decoded instruction re-marks the "
          "instruction as data, and both references come back relocated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
