#!/usr/bin/env python3
"""Exported labels inside a segment keep their export.  Ledger DSM-122.

A segment's interior exported names (`EXPORT name` on a label inside a PROC:
an OMF `$E6` GLOBAL with priv=0) were written back as plain labels: only a
label DSM-82's second pass forced, or an `End*` marker, got an `EXPORT`
line.  Across the corpus the decompiles dropped 5407 of 7975 exported names,
and anything linking against them could no longer resolve them.

The fixture: one PROC exporting a code entry and a data label from inside.
Checks (default options):
  - the round trip has a priv=0 GLOBAL for each of `Second` and `Table`;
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
Main\t\tPROC\tEXPORT
\t\tEXPORT\tSecond
\t\tEXPORT\tTable
\t\tclc
\t\txce
\t\trep\t#$30
\t\tLONGA\tON
\t\tLONGI\tON
\t\tjsr\tSecond
\t\trtl
Second\t\tlda\tTable
\t\tsta\tTable+2
\t\trts
Table\t\tdc.w\t1,2
\t\tENDP
\t\tEND
"""

GLOBAL_RE = re.compile(r"\$E[36] (?:GLOBAL|ENTRY)\s+sym=(\S+) type=\$[0-9A-F]+ priv=(\d)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def exports(dumpiigs, omf):
    out = run([dumpiigs, omf]).stdout
    return {m.group(1) for m in GLOBAL_RE.finditer(out) if m.group(2) == "0"}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(here, "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    asm = os.path.abspath(a.asmiigs)
    dumpiigs = find_dumpiigs(asm)
    if not os.path.exists(dumpiigs):
        print("FAIL: dumpiigs not found at " + dumpiigs)
        return 1

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm122_") as td:
        s, o = os.path.join(td, "x.s"), os.path.join(td, "x.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([asm, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        want = exports(dumpiigs, o)
        if not {"Second", "Table"} <= want:
            print("FAIL: the synthetic itself does not export Second/Table: %r" % sorted(want))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        rr = run([asm, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            got = exports(dumpiigs, r)
            missing = sorted({"Second", "Table"} - got)
            if missing:
                fails.append("exports lost in the round trip: %r" % missing)
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")

    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: interior exported labels keep their export")
    return 0


if __name__ == "__main__":
    sys.exit(main())
