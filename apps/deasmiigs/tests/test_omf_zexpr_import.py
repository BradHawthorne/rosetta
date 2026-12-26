#!/usr/bin/env python3
"""An object with a ZEXPR import is read as OMF and keeps it.  Ledger DSM-129.

asmiigs writes a direct-page reference to an imported symbol (`sta <hold`,
`IMPORT hold`) as a ZEXPR ($EC) record (ASM-75).  lib65816's reader decoded
an imported name only from EXPR/LEXPR, so `omf_read` refused the object
("deferred constraints require linking") and deasmiigs fell back to
decompiling the FILE as a raw binary: SCSIM.Misc's `slow_down` /
`restore_cya` (`sta <cyareg_hold`) turned its 46 segments into one `~MAIN`
of header bytes -- 99 lost sites and a SIZE failure.

Checks (default options):
  - the decompile is OMF-shaped (a `PROC` per segment), not a raw binary;
  - both ZEXPR records (offset, width, name) round-trip;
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
slow\t\tPROC\tEXPORT
\t\tIMPORT\thold
\t\tsta\t<hold
\t\tlda\t<hold
\t\trtl
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def zexprs(dumpiigs, path):
    out, cur = [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = re.search(r"\+([0-9A-Fa-f]+)\s+\$EC ZEXPR\s+numbytes=(\d+)", line)
        if m:
            cur = [int(m.group(2))]
            continue
        m = re.search(r"PushLabel.*label=(\S+)", line)
        if cur is not None and m:
            out.append((cur[0], m.group(1)))
            cur = None
    return out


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
    with tempfile.TemporaryDirectory(prefix="dsm129_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        orig = zexprs(dump, o)
        if len(orig) != 2:
            print("FAIL: fixture needs two ZEXPR records, got %r" % (orig,))
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        if not re.search(r"^slow\s+PROC\b", text, re.M):
            fails.append("decompile is not OMF-shaped (no `slow PROC`): read as a raw binary")
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        else:
            back = zexprs(dump, r)
            if back != orig:
                fails.append("ZEXPR records did not round-trip\n    orig %r\n    back %r"
                             % (orig, back))
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
                fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a ZEXPR import is read as OMF and round-trips")
    return 0


if __name__ == "__main__":
    sys.exit(main())
