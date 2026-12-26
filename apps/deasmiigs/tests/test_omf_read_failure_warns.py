#!/usr/bin/env python3
"""An OMF-shaped file the reader refuses is reported, not silently read raw.
Ledger DSM-130.

deasmiigs's auto-detect checks the OMF header (`omf_is_valid`) and then
reads the file; when the read failed it fell back to decompiling the file
as a raw binary and said nothing.  That is how SCSIM.Misc (DSM-129: a ZEXPR
import the reader refused) came back as one `~MAIN` of header bytes with
exit 0, unnoticed until the corpus oracle counted 99 lost sites.

The fixture assembles `sta <hold` (IMPORT hold) and patches the ZEXPR
record's opcode to BEXPR ($ED) with width 1, which the reader still
refuses.  Checks:
  - deasmiigs's stderr names the file as not read as OMF and gives the
    reader's reason;
  - the fallback still happens (the raw decode is written), so callers that
    relied on it keep working.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tOFF
\t\tLONGI\tOFF
slow\t\tPROC\tEXPORT
\t\tIMPORT\thold
\t\tsta\t<hold
\t\trtl
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm130_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        b, d = os.path.join(td, "bad.omf"), os.path.join(td, "d.s")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        data = bytearray(open(o, "rb").read())
        i = data.find(bytes([0xEC, 0x01, 0x83]))
        if i < 0:
            print("FAIL: fixture has no ZEXPR record to patch")
            return 1
        data[i] = 0xED
        with open(b, "wb") as fh:
            fh.write(data)
        rd = run([a.deasmiigs, b, "-o", d])
        err = rd.stderr or ""
        if not re.search(r"not read as OMF", err):
            fails.append("no warning that the file was not read as OMF; stderr: %r"
                         % err[-400:])
        elif not re.search(r"BEXPR|\$ED|expression", err):
            fails.append("the warning gives no reason; stderr: %r" % err[-400:])
        if not os.path.exists(d):
            fails.append("the raw-binary fallback wrote no output")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: an OMF-shaped file the reader refuses is reported")
    return 0


if __name__ == "__main__":
    sys.exit(main())
