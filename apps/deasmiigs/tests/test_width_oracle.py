#!/usr/bin/env python3
"""A relocation record is a width oracle.  Ledger DSM-85.

`LineEdit`'s `LEClick` opens `ldx #$0008 / jsr Other`.  The linear walk enters
the PROC with 8-bit indexes, reads `ldx #$08`, and the `jsr`'s bytes become
`brk #$20 / brk #$00` -- with the `jsr`'s INTERSEG record now sitting under a
`brk` operand where no path can name it.  124 sites across the corpus were
lost that way, every one emitted as `brk #$xx`.

DSM-27 already chooses an immediate's width by asking which reading survives
longer before an instruction covers a LABEL.  A relocation record is the
sharper oracle: it says "an operand of THIS size starts HERE", so a decode
that covers a record's first byte anywhere but at opcode+1 with the matching
size contradicts the object.  The straddle walk now counts that exactly as it
counts a label.

The fixture reproduces the shape: a PROC entered with 8-bit widths whose first
instruction is a 16-bit immediate followed by a cross-segment call.  Asserted:
the call's INTERSEG record comes back, the immediate is emitted 16-bit, and the
bytes are unchanged.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         LONGI ON
         LDX  #$0008
         JSR  far
         LDA  #$12
         RTL
         ENDP
SEGB     PROC
         ENTRY far
far      NOP
         RTL
         ENDP
"""

INTER_RE = re.compile(r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r"^  segment (\d+) .*name=\"([^\"]*)\"")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def inters(dumpiigs, path, segname):
    out, cur = [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            continue
        if cur != segname:
            continue
        m = INTER_RE.search(line)
        if m:
            out.append((int(m.group(1)), int(m.group(2)), int(m.group(3), 16), int(m.group(4)), int(m.group(5), 16)))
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
        s = os.path.join(td, "wo.s")
        omf = os.path.join(td, "wo.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ia = inters(args.dumpiigs, omf, "SEGA")
        if len(ia) != 1 or ia[0][0] != 2 or ia[0][2] != 4:
            print("FAIL: the fixture should carry one size-2 cINTERSEG at $0004 (the "
                  "jsr operand after a 3-byte ldx), got %r -- it no longer exercises "
                  "DSM-85" % (ia,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        if not re.search(r"ldx\s+#\$0008", text, re.I):
            fails.append("`ldx #$0008` was not emitted as a 16-bit immediate: the width "
                         "decision ignored the record that starts two bytes later (DSM-85)")
        if re.search(r"^\s+brk\s", text, re.M | re.I):
            fails.append("a `brk` was emitted: the jsr's bytes were decoded as instructions "
                         "of the wrong width")
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        ib = inters(args.dumpiigs, rt, "SEGA")
        if ib != ia:
            fails.append("the jsr's INTERSEG record did not come back\n"
                         "    original    %r\n    reassembled %r" % (ia, ib))
        ca = segment_code(omf); cb = segment_code(rt)
        sa = next((d for n, d in ca if n == "SEGA"), None) if ca else None
        sb = next((d for n, d in cb if n == "SEGA"), None) if cb else None
        if sa is None or sb is None or sa != sb:
            fails.append("SEGA's code bytes changed")
        if fails:
            for line in text.splitlines():
                l = line.lower()
                if "ldx" in l or "jsr" in l or "brk" in l or "longi" in l:
                    print("    " + line.rstrip())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a relocation record decides the immediate's width, and the call it "
          "protects comes back relocated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
