#!/usr/bin/env python3
"""An INTERSEG field into an ORG'd segment keeps its record.  Ledger DSM-128.

asmiigs stores an intersegment field as the TARGET segment's ORG plus the
offset (OMF_ADDRESS_CONVENTIONS.md): GQuit's `seg_e0` reaches `seg_e1`
(`ORG $E1D200`) with `sta >save_area,X` and `lda #save_area` / `ldy #^save_area`, whose fields
hold `$E1D7E5` / `$D7E5` for a record of `segoff=$05E5`.  DSM-50's
placeholder guard accepted a field equal to the bare offset (or LOOPX-04's
linked address) and declined these to literals (`sta >$E1D7E5,X`,
`lda #$D7E5`): most of GQuit's 77 lost sites.

Checks (default options):
  - every cINTERSEG (offset, size, segment, target) round-trips, for
    `>far,X`, `>far,X` read, `#far` and the bank word `#^far`
    (shift=-16, whose field keeps the unshifted ORG + offset);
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
Code\t\tPROC\tEXPORT
\t\tIMPORT\tfar
\t\tldx\t#4
loop\t\tlda\t$00,X
\t\tsta\t>far,X
\t\tlda\t>far,X
\t\tdex
\t\tbpl\tloop
\t\tlda\t#far
\t\tldy\t#^far
\t\tsta\t>$E10000
\t\trtl
\t\tENDP
Vars\t\tPROC\tEXPORT,ORG $E1D200
\t\tds\t$5E5
far\t\tENTRY
\t\tds\t8
\t\tENDP
\t\tEND
"""

INTERSEG_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def intersegs(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = INTERSEG_RE.search(line)
        if m:
            out.append((int(m.group(3), 16), int(m.group(1)), int(m.group(2)),
                        int(m.group(4)), int(m.group(5), 16)))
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
    with tempfile.TemporaryDirectory(prefix="dsm128_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = intersegs(dump, o)
        if len(orig) != 4:
            print("FAIL: fixture needs four cINTERSEGs, got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = intersegs(dump, r)
            if back != orig:
                fails.append("cINTERSEGs did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: INTERSEG fields into an ORG'd segment keep their records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
