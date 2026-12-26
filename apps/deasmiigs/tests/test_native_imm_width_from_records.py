#!/usr/bin/env python3
"""The records say how wide an immediate is.  Ledger DSM-138.

`--native --longa --longi` forces 16-bit registers over code that is 8-bit.
In ProDOS 8 MliSrc, `ldx #$1F / lda #$00 / sta $D800,Y` traced as
`ldx #$A91F / brk #$99`, and the trace lost what followed, relocated
operands included.  At a 16-bit m/x immediate with no record of its own,
the tracer and gap recovery now decode ahead both ways as far as the first
relocation record: when the 8-bit reading fits that record and the 16-bit
one cuts it (or meets a `brk` first), the immediate is 8-bit.

The fixture is MliSrc's PROCTHREE+$10B9 ($3E39), kept with its field bytes
(the targets sit at their $FExx offsets), reached by a `jmp` from the entry.

Checks (`--native --longa --longi`):
  - every relocation record (offset, size) round-trips;
  - the decompile reassembles to the same code bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from dumpiigs_path import find_dumpiigs  # noqa: E402

SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tOFF
\t\tLONGI\tOFF
Tbl\t\tPROC\tEXPORT
\t\tjmp\tgo
go\t\tdc.b\t$A2,$1F,$A9,$00,$99,$00,$D8,$C8,$CA,$10,$F9,$A9
\t\tdc.b\t$06,$AA,$0D
\t\tdc.w\tLFEA4
\t\tdc.b\t$A8,$BD
\t\tdc.w\tLFE6A
\t\tdc.b\t$99,$00,$D8,$88,$CA,$D0,$F6,$AD
\t\tdc.w\tLFE71
\t\tdc.b\t$4A,$4A,$4A,$4A,$AA,$99,$07,$D8,$AD
\t\tdc.w\tLFE8F
\t\tdc.b\t$29,$03,$E0,$0D,$D0,$02,$29,$01,$99,$09,$D8,$29
\t\tdc.b\t$02
\t\tds\t$FE30
LFE6A\t\tds\t$7
LFE71\t\tds\t$1E
LFE8F\t\tds\t$15
LFEA4\t\tds\t$1
\t\trts
\t\tENDP
\t\tEND
"""

FLAGS = ["--native", "--longa", "--longi"]


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def relocs(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = re.search(r"\$(?:E2 RELOC|F5 cRELOC)\s+size=(\d+) shift=(-?\d+) "
                      r"off=\$([0-9A-F]+) val=\$([0-9A-F]+)", line)
        if m:
            out.append((int(m.group(3), 16), int(m.group(1))))
            continue
        m = re.search(r"page=(\d+) off=\$([0-9A-F]+) abs=\$([0-9A-F]+)", line)
        if m:
            out.append((int(m.group(3), 16), 2))
    return sorted(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", default=None)
    a = ap.parse_args()
    dump = a.dumpiigs or find_dumpiigs(a.asmiigs)
    if not os.path.exists(dump):
        print("FAIL: dumpiigs not found at %s" % dump)
        return 1
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm138_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = relocs(dump, o)
        if len(orig) != 5:
            print("FAIL: fixture needs 5 relocation records (the jmp and four "
                  "operands), got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d, *FLAGS]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = relocs(dump, r)
            if back != orig:
                fails.append("relocation records did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: the records set the immediate's width under --native --longa --longi")
    return 0


if __name__ == "__main__":
    sys.exit(main())
