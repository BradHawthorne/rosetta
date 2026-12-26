#!/usr/bin/env python3
"""A high-byte immediate into an ORG'd segment keeps its record.  Ledger DSM-131.

`ldx #<msg / ldy #>msg` writes two size-1 records, shift 0 and shift -8.
In an ORG'd segment asmiigs stores the byte of the LOADED address, ORG plus
offset (OMF_ADDRESS_CONVENTIONS.md; DSM-108 / DSM-128 for wider fields), so
P8 MliSrc's `PROCONE` (`ORG $2000`) holds `$23` for a record of `$032A`.
DSM-105's byte-window speller compared the field with the bare offset's
byte, so the high byte declined to `ldy #$23`; the interseg form (`lda
#>far` into `PROCTHREE`, `ORG $DE00`) likewise: ten of MliSrc's 13 lost
sites.  The low byte matched only because both ORGs are page-aligned.

Checks (default options):
  - every size-1 cRELOC and cINTERSEG (offset, shift, value / target)
    round-trips, for the local `#<msg` / `#>msg` and the cross-segment
    `#<far` / `#>far`;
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
Code\t\tPROC\tORG $2000
\t\tIMPORT\tfar
\t\tldx\t#<msg
\t\tldy\t#>msg
\t\tjsr\tsub
\t\tlda\t#<far
\t\tsta\t$06
\t\tlda\t#>far
\t\tsta\t$07
\t\trts
sub\t\tstx\t$08
\t\tsty\t$09
\t\trts
\t\tds\t$300
msg\t\tdc.b\t'HI',0
\t\tENDP
Vars\t\tPROC\tEXPORT,ORG $DE00
\t\tds\t$1EC8
far\t\tENTRY
\t\tds\t8
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def byte_records(dumpiigs, path):
    out, seg = [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = re.match(r"\s+segment (\d+)", line)
        if m:
            seg = int(m.group(1))
            continue
        m = re.search(r"\$F5 cRELOC\s+size=1 shift=(-?\d+) off=\$([0-9A-F]+) val=\$([0-9A-F]+)", line)
        if m:
            out.append((seg, "R", int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16)))
            continue
        m = re.search(r"\$F6 cINTERSEG\s+size=1 shift=(-?\d+) off=\$([0-9A-F]+) seg=(\d+) segoff=\$([0-9A-F]+)", line)
        if m:
            out.append((seg, "I", int(m.group(1)), int(m.group(2), 16),
                        (int(m.group(3)), int(m.group(4), 16))))
    return sorted(out, key=repr)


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
    with tempfile.TemporaryDirectory(prefix="dsm131_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = byte_records(dump, o)
        if len(orig) != 4 or {k[2] for k in orig} != {0, -8}:
            print("FAIL: fixture needs two low-byte and two high-byte records, got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = byte_records(dump, r)
            if back != orig:
                fails.append("byte records did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: byte-window immediates into ORG'd segments keep their records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
