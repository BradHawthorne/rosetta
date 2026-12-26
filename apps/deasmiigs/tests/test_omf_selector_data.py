#!/usr/bin/env python3
"""A shift=-8/+8 record in a data field keeps its record.  Ledger DSM-123.

`pea AnRTL-1<<8` (an RTL frame) and `pea fst_count>>8` carry a size=2
cRELOC with shift=+8 / shift=-8, and DSM-33/ASM-66 spell them in code.  When
the bytes are left in a DB run -- code nothing reaches, or a table --
the emitter wrote them as plain bytes and the record was dropped; asmiigs
assembles `DW Label-1<<8` / `DW Label>>8` with the same record.

Checks (default options):
  - both data fields are spelled with `<<8` / `>>8`;
  - the size=2 cRELOCs (offset, shift, value) round-trip;
  - the decompile reassembles to the same bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from dumpiigs_path import find_dumpiigs  # noqa: E402

SRC = """\t\tMACHINE\t65816
\t\tLONGA\tOFF
\t\tLONGI\tOFF
Main\t\tPROC
\t\tjsl\tWork
\t\trtl
\t\tENDP
Work\t\tPROC
\t\tlda\t#$01
\t\tsta\t$10
Fin\t\trtl
Frames\t\tdc.w\tFin-1<<8
\t\tdc.w\tFin>>8
\t\tdc.w\t$1234
\t\tENDP
\t\tEND
"""

CRELOC_RE = re.compile(
    r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+val=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r'^\s*segment (\d+) .*name="([^"]*)"')


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def shifted(dumpiigs, path):
    out, cur = [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            continue
        m = CRELOC_RE.search(line)
        if m and int(m.group(2)) in (8, -8):
            out.append((cur, int(m.group(1)), int(m.group(2)),
                        int(m.group(3), 16), int(m.group(4), 16)))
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

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm123_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = shifted(dump, o)
        if len(orig) != 2:
            print("FAIL: fixture needs two shifted cRELOCs, got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        for op in ("<<8", ">>8"):
            if not re.search(r"^\s*(?:\S+\s+)?DW\s+\S+%s\s*(?:;.*)?$" % re.escape(op),
                             text, re.M):
                fails.append("no `DW ...%s` field in the decompile" % op)
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = shifted(dump, r)
            if back != orig:
                fails.append("shifted cRELOCs did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if open(o, "rb").read() != open(r, "rb").read():
                from_bytes = None
                try:
                    sys.path.insert(0, os.path.join(os.path.dirname(
                        os.path.abspath(__file__)), "..", "..", "..", "scripts"))
                    from corpus_roundtrip import segment_code  # noqa: E402
                    from_bytes = ([c for _, c in segment_code(o)] ==
                                  [c for _, c in segment_code(r)])
                except Exception as e:  # pragma: no cover
                    fails.append("could not compare segment bytes: %s" % e)
                if from_bytes is False:
                    fails.append("segment bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: shift=-8/+8 records in data fields round-trip as DW Label<<8 / >>8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
