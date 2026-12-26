#!/usr/bin/env python3
"""`Proc-1` is a reference to a label, not a location of its own.  Ledger DSM-93.

Since ASM-60 the objects carry what the toolbox's call tables always said:
`dc.l Proc-1`, the RTL-adds-one dispatch convention, as a relocation whose
target is one byte BEFORE an entry.  DSM-54 seeds every relocation target as
a label and DSM-88 lets a non-store reference through the mid-instruction
guard, so that byte -- the last byte of whatever precedes the entry -- got a
label, the emitter split the instruction around it, and four corpus modules
lost code identity.

The rule: a target one byte before a LABELLED address gets no label of its
own, and the data emitters spell the reference `Proc-1`, which relocates
(ASM-60).

The fixture: `DC.W loc-1` where `loc` is an ENTRY preceded by a three-byte
`lda #$1234`, so `loc-1` is the immediate's high byte.  The PROC opens
with `BRA go` over the table word: since DSM-135 a decode that cuts a
relocation record is not code, so the `lda` must be reached by flow, not
by tracing through the `DC.W` from the entry.  Asserted: the
cRELOC comes back, the `lda` is emitted whole, the field is spelled with a
`-1`, and the bytes are unchanged.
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
         EXPORT loc
         BRA  go
         DC.W loc-1
go       LDA  #$1234
loc      RTS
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
        s = os.path.join(td, "dm1.s")
        omf = os.path.join(td, "dm1.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ra = relocs(args.dumpiigs, omf, "SEGA")
        # DC.W at 2 -> loc-1 = 6 (lda #$1234 occupies 4..6, loc is 7).
        if ra != [(2, 0, 2, 6)]:
            print("FAIL: the fixture should carry one size-2 cRELOC at $0002 -> $0006, got %r "
                  "-- it no longer exercises DSM-93 (ASM-60 must relocate `loc-1`)" % (ra,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        if not re.search(r"^\S*\s+lda\s+#\$1234", text, re.M | re.I):
            fails.append("`lda #$1234` was not emitted whole: a label landed on its high "
                         "byte (the `loc-1` target) and split it")
        if not re.search(r"^\s+DW\s+\S+-1\b", text, re.M):
            fails.append("the field was not spelled `label-1`")
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        rb = relocs(args.dumpiigs, rt, "SEGA")
        if rb != ra:
            fails.append("the cRELOC did not come back\n    original    %r\n    reassembled %r"
                         % (ra, rb))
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
    print("PASS: a target one byte before an entry is spelled `Entry-1`, gets no label, "
          "and the instruction before the entry survives")
    return 0


if __name__ == "__main__":
    sys.exit(main())
