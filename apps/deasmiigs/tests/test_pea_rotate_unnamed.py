#!/usr/bin/env python3
"""`pea (Label-1)<<8` keeps its relocation when Label is not an exported name.

Tool Locator's Dispatch does `pea AnRTL-1>>8` / `pea AnRTL-1<<8`, where `AnRTL`
is an ENTRY label.  Until GSOS61-39 an ENTRY was an OMF GLOBAL, so deasmiigs
knew the name and spelled `pea AnRTL-1<<8`.  An ENTRY is file-scope now: the
object no longer names the label, the rotate recogniser
(dsm33_spell_anchor_delta) found no name for `(val>>8)+1`, fell through to the
literal `pea $0600`, and the reassembled object lost the cRELOC
(reloc_fidelity: tl_tl, 1-2 R2 sites MISSING after badb56f).

The record is the evidence: a same-segment cRELOC at a PEA operand whose low
byte is 0 and whose high byte plus one lands inside the segment is a rotated
label.  When no symbol names that site, spell it `<anchor>+$delta-1<<8` (the
anchor is the nearest label at or before it, or the segment name), which
asmiigs turns back into the same relocated value.

Asserted: the relocation set is identical after a decompile + reassemble, and
the recovered source does not contain the literal `pea $0600`.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "..", "scripts"))
import omf_sites  # noqa: E402

SRC = """ MACHINE 65816
 LONGA ON
 LONGI ON
Dispatch PROC EXPORT
 ENTRY AnRTL
 PEA AnRTL-1>>8
 PEA AnRTL-1<<8
 RTS
AnRTL RTL
 ENDP
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "deasmiigs", "dumpiigs"):
        ap.add_argument("--" + t, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as td:
        def p(n):
            return os.path.join(td, n)
        with open(p("pr.s"), "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([a.asmiigs, p("pr.s"), "-o", p("pr.omf")])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        orig = omf_sites.parse_sites(omf_sites.dump_text(a.dumpiigs, p("pr.omf")))
        rot = [k for k in orig if k[1] == 4]
        if len(orig) != 2 or not rot:
            print("FAIL: fixture no longer carries the rotated-label cRELOC: %r" % (orig,))
            return 1
        r = run([a.deasmiigs, p("pr.omf"), "-o", p("rec.s")])
        if r.returncode != 0:
            print("FAIL: deasmiigs failed\n" + r.stdout[-800:] + r.stderr[-800:])
            return 1
        text = open(p("rec.s"), encoding="utf-8", errors="replace").read()
        if re.search(r"(?i)\bpea\s+\$0600\b", text):
            print("FAIL: the rotated label was printed as the literal `pea $0600`:")
            for ln in text.splitlines():
                if re.search(r"(?i)\bpea\b", ln):
                    print("    " + ln.rstrip())
            return 1
        r = run([a.asmiigs, p("rec.s"), "-o", p("rec.omf")])
        if r.returncode != 0:
            print("FAIL: recovered source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        back = omf_sites.parse_sites(omf_sites.dump_text(a.dumpiigs, p("rec.omf")))
        if back != orig:
            print("FAIL: relocation set differs after round trip\n  original %r\n  back     %r"
                  % (orig, back))
            return 1
    print("PASS: pea (Label-1)<<8 keeps its cRELOC when Label has no exported name")
    return 0


if __name__ == "__main__":
    sys.exit(main())