#!/usr/bin/env python3
"""A direct-page operand with a size=1 cINTERSEG keeps its record.
Ledger DSM-125.

bank0.dispatcher's `sta <d_class` / `bit <d_class` name a direct-page
variable that another segment defines (`dsptch_vars`); asmiigs writes a
size=1 cINTERSEG for the one-byte field.  The decompile wrote the field as
a literal (`sta $16`) and the record was lost -- four of the corpus's lost
sites.  `sta <&SEGREF(Vars,$0016)` assembles to the same record.

Checks (default options):
  - every size=1 cINTERSEG (offset, segment, target offset) round-trips,
    for `<x` and `<x,X` (asmiigs refuses a relocatable `(x),Y` / `[x],Y`);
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
Vars\t\tPROC
\t\tds\t22
dcl\t\tENTRY
\t\tds\t2
ptr\t\tENTRY
\t\tds\t3
\t\tENDP
Code\t\tPROC
\t\tIMPORT\tdcl
\t\tsta\t<dcl
\t\tbit\t<dcl
\t\tlda\t<dcl,X
\t\trtl
\t\tENDP
\t\tEND
"""

INTERSEG_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def one_byte(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = INTERSEG_RE.search(line)
        if m and int(m.group(1)) == 1:
            out.append((int(m.group(3), 16), int(m.group(4)), int(m.group(5), 16)))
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
    with tempfile.TemporaryDirectory(prefix="dsm125_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = one_byte(dump, o)
        if len(orig) != 3:
            print("FAIL: fixture needs three size=1 cINTERSEGs, got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = one_byte(dump, r)
            if back != orig:
                fails.append("size=1 cINTERSEGs did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: direct-page operands keep their size=1 cINTERSEG")
    return 0


if __name__ == "__main__":
    sys.exit(main())
