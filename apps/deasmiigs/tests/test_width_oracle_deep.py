#!/usr/bin/env python3
"""The record that decides a width may sit beyond the lookahead.  Ledger DSM-90.

DSM-85 made a relocation record a width oracle: a decode that covers a
record's first byte anywhere but at opcode+1 with the matching size
contradicts the object.  It looks eight instructions ahead.  `MISC.TOOLS/
Queue` reads `ldy #$0006` 8-bit and produces NINE instructions of noise
before the `jsr`'s INTERSEG record can contradict anything, so both readings
look clean to the window, the tie keeps the wrong width, and the record is
lost under a `brk`.

The record does not move; only the window does.  The oracle now walks each
reading to the FIRST record start in front of the instruction, at whatever
distance, and asks whether that reading puts an opcode of the matching size
immediately before it.  Only a verdict against the current width and for the
alternative switches.

The fixture reproduces the shape with the distance made explicit: a PROC
entered with 8-bit indexes, `ldx #$0106`, nine two-byte immediates, then a
cross-segment call.  Read 8-bit the `ldx` is two bytes, the stray `$01`
pairs with the next opcode as `ora ($A9,X)`, and every immediate after it is
read one byte late -- eleven instructions before the call's opcode is
covered.  (The high byte is $01 rather than $00 so the misreading contains no
`brk`: the tracer ends flow at a `brk`, gap recovery then synthesises an
entry label at the byte after it, and that artifact of the wrong reading is
what the right reading would be judged against.)  Asserted: the immediate
comes back 16-bit, no `brk` is emitted, the call's INTERSEG record returns,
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
         LONGA OFF
         LONGI OFF
SEGA     PROC
         LONGI ON
         LDX  #$0106
         LDA  #$12
         LDA  #$12
         LDA  #$12
         LDA  #$12
         LDA  #$12
         LDA  #$12
         LDA  #$12
         LDA  #$12
         LDA  #$12
         JSR  far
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
        s = os.path.join(td, "deep.s")
        omf = os.path.join(td, "deep.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ia = inters(args.dumpiigs, omf, "SEGA")
        # 3 (ldx) + 9 * 2 (lda) = 21: the jsr opcode; its operand is at 22.
        if len(ia) != 1 or ia[0][0] != 2 or ia[0][2] != 22:
            print("FAIL: the fixture should carry one size-2 cINTERSEG at $0016 (the "
                  "jsr operand after a 3-byte ldx and nine 2-byte immediates), got %r "
                  "-- it no longer exercises DSM-90" % (ia,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        if not re.search(r"ldx\s+#\$0106", text, re.I):
            fails.append("`ldx #$0106` was not emitted as a 16-bit immediate: the record "
                         "that decides it sits eleven instructions ahead, beyond the "
                         "eight-deep window (DSM-90)")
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
                if "ldx" in l or "jsr" in l or "brk" in l or "longi" in l or "ora" in l:
                    print("    " + line.rstrip())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: the first record ahead decides the immediate's width however far "
          "away it is, and the call it protects comes back relocated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
