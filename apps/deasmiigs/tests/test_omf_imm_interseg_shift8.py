#!/usr/bin/env python3
"""`lda #far>>8` across segments keeps its shift=-8 cINTERSEG.  Ledger DSM-126.

SCM installs its GS/OS vectors with `lda #inline_entry / sta >$E100A9 /
lda #inline_entry>>8 / sta >$E100AA`, where `inline_entry` is in another
segment.  The second operand's field holds the target offset itself and
carries a size=2 shift=-8 cINTERSEG.  deasmiigs spelled a shift=-8 immediate
only as `#>&SEGREF(...)` -- the field holding target>>8 -- and wrote this
one as the literal `lda #$0400`: four of the corpus's lost sites (SCM).
`lda #&SEGREF(seg,off)>>8` assembles to the same record.

Checks (default options, 16-bit object):
  - every size=2 cINTERSEG (offset, shift, segment, target) round-trips;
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
\t\tLONGA\tON
\t\tLONGI\tON
Vars\t\tPROC
\t\tds\t$400
far\t\tENTRY
\t\trtl
\t\tENDP
Code\t\tPROC
\t\tIMPORT\tfar
\t\tlda\t#far
\t\tsta\t>$E100A9
\t\tlda\t#far>>8
\t\tsta\t>$E100AA
\t\trtl
\t\tENDP
\t\tEND
"""

INTERSEG_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def two_byte(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = INTERSEG_RE.search(line)
        if m and int(m.group(1)) == 2:
            out.append((int(m.group(3), 16), int(m.group(2)), int(m.group(4)),
                        int(m.group(5), 16)))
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
    with tempfile.TemporaryDirectory(prefix="dsm126_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = two_byte(dump, o)
        if sorted(x[1] for x in orig) != [-8, 0]:
            print("FAIL: fixture needs a shift-0 and a shift=-8 cINTERSEG, got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = two_byte(dump, r)
            if back != orig:
                fails.append("size=2 cINTERSEGs did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: `lda #far>>8` keeps its shift=-8 cINTERSEG")
    return 0


if __name__ == "__main__":
    sys.exit(main())
