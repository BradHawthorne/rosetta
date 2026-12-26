#!/usr/bin/env python3
"""An INTERSEG with a wrapped offset into an ORG'd segment keeps its record.
Ledger DSM-132.

GQuit's loader copies its language-card code with `lda #e1_end-b0e1_obj_pstn-1`
before `mvn`: a cross-segment difference whose INTERSEG names `seg_e1`
(`ORG $E1D200`) with a target offset that wraps negative ($FF1E3783), the
field holding ORG + offset mod 2^16 = $0983.  DSM-128 accepts ORG + offset,
but `disasm_interseg_field_linked` first refused any target past its
segment's end, so both copy lengths declined to literals (`lda #$0983`,
`lda #$0FF3`).  asmiigs writes the identical record for
`#&SEGREF(Vars,$FF1E3783)`.

Checks (default options):
  - both cINTERSEG/INTERSEG records (offset, size, segment, target)
    round-trip;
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
Code\t\tPROC
\t\tlda\t#&SEGREF(Vars,$FF1E3783)
\t\tsta\t$06
\t\tlda\t#&SEGREF(Low,$FF1F3FF3)
\t\tsta\t$08
\t\trtl
\t\tENDP
Low\t\tPROC\tEXPORT,ORG $E0D000
\t\tds\t$FF4
\t\tENDP
Vars\t\tPROC\tEXPORT,ORG $E1D200
\t\tds\t$FC8
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def intersegs(dumpiigs, path):
    out = []
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = re.search(r"\$E3 INTERSEG\s+size=(\d+) shift=(-?\d+) off=\$([0-9A-F]+) "
                      r"file=\d+ seg=(\d+) target=\$([0-9A-F]+)", line)
        if m:
            out.append((int(m.group(3), 16), int(m.group(1)), int(m.group(2)),
                        int(m.group(4)), int(m.group(5), 16)))
            continue
        m = re.search(r"\$F6 cINTERSEG\s+size=(\d+) shift=(-?\d+) off=\$([0-9A-F]+) "
                      r"seg=(\d+) segoff=\$([0-9A-F]+)", line)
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
    with tempfile.TemporaryDirectory(prefix="dsm132_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = intersegs(dump, o)
        if len(orig) != 2:
            print("FAIL: fixture needs two INTERSEG records, got %r" % (orig,))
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
                fails.append("INTERSEG records did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a wrapped INTERSEG into an ORG'd segment keeps its record")
    return 0


if __name__ == "__main__":
    sys.exit(main())
