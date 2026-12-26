#!/usr/bin/env python3
"""A RELOC with a wrapped value in an ORG'd segment keeps its record.
Ledger DSM-133.

GQuit's `seg_e0` (`ORG $E0D000`) copies code down with `ldy #$1010` /
`mvn`, whose RELOC carries the value $FF1F4010: ORG + value wraps to the
field.  The 16-bit immediate cRELOC branch read only the value's low word
($4010, outside the segment), found no label and declined to a literal.
asmiigs writes the identical record for `ldy #Low+$FF1F4010` (the PROC
label at offset 0 plus the value).

Checks (default options):
  - the RELOC (offset, size, shift, value) round-trips;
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
Low\t\tPROC\tEXPORT,ORG $E0D000
\t\tldy\t#Low+$FF1F4010
\t\tlda\t#$0003
\t\tmvn\t$E0,$00
\t\trtl
\t\tds\t$40
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def relocs(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = re.search(r"\$(?:E2 RELOC|F5 cRELOC)\s+size=(\d+) shift=(-?\d+) "
                      r"off=\$([0-9A-F]+) val=\$([0-9A-F]+)", line)
        if m:
            out.append((int(m.group(3), 16), int(m.group(1)), int(m.group(2)), int(m.group(4), 16)))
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
    with tempfile.TemporaryDirectory(prefix="dsm133_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = relocs(dump, o)
        if len(orig) != 1 or orig[0][3] < 0x10000:
            print("FAIL: fixture needs one wrapped RELOC, got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = relocs(dump, r)
            if back != orig:
                fails.append("RELOC record did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a wrapped RELOC in an ORG'd segment keeps its record")
    return 0


if __name__ == "__main__":
    sys.exit(main())
