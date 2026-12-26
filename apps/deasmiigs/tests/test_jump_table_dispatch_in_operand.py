#!/usr/bin/env python3
"""A `7C` byte inside a traced instruction's operand is not a dispatch.
Ledger DSM-134.

`find_and_resolve_jump_tables` scans raw bytes for `jmp (abs,X)` (7C lo hi)
and the dispatch patterns, and the early pass (DSM-79) marks every table it
returns as data, clearing the code bits.  GQuit's `jsl >loader_install`
(ORG $6800, so the field is $007C6E) carries a 7C in its operand; with the
next opcode it read as `jmp ($9000,X)`, and seg_e0's live fall-through code
at $9000 (`dey / dey / tya / sta [$00] ...`) became a "Jump table" of DW,
stopping the trace of the `bne` falling into it and losing an INTERSEG.

The fixture's `jsl $7C1234` puts 7C in the bank byte; with `tsb $00` after
it the scan saw `jmp ($0004,X)`, a "table" over the `tsb` and the first
`jsr sub`, whose record moved.

Checks (default options):
  - every cRELOC (offset, size, shift, value) round-trips;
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
Code\t\tPROC
\t\tjsl\t$7C1234
\t\ttsb\t$00
\t\tjsr\tsub
\t\tjsr\tsub
\t\trtl
sub\t\tinc\t$12
\t\trts
\t\tds\t$0D20-*+Code
\t\tdc.b\t1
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
            out.append((int(m.group(3), 16), int(m.group(1)), int(m.group(2)),
                        int(m.group(4), 16)))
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
    with tempfile.TemporaryDirectory(prefix="dsm134_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = relocs(dump, o)
        if len(orig) != 2:
            print("FAIL: fixture needs two cRELOCs, got %r" % (orig,))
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
                fails.append("cRELOCs did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a 7C inside a traced operand is not read as a dispatch")
    return 0


if __name__ == "__main__":
    sys.exit(main())
