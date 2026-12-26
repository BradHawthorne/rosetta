#!/usr/bin/env python3
"""Jump-table targets are traced in the state their dispatch runs in.
Ledger DSM-127.

Console.aii's `in_command short / jmp (comp_tbl,X)` dispatches 8/8 (the
`short` macro is only `LongA Off / LongI Off`), and the early jump-table pass
traced every target in the object's prior: `comp_vp_left`'s `sec / sbc #32 /
bpl ...` came out `sec / sbc #$1020 / cop #$A9 ...` and the relocated operand
that follows was swallowed -- one of the corpus's lost sites.

Checks (default options; the object starts LONGA ON and the dispatch is
reached after `sep #$30`):
  - `compA` decodes `sbc #$20` and `compB` `cmp #$28` (8-bit immediates);
  - the decompile reassembles to the same code bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tON
\t\tLONGI\tON
Main\t\tPROC\tEXPORT
\t\trep\t#$30
\t\tlda\t#$1234
\t\tsep\t#$30
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tldx\t$10
\t\tjmp\t(tbl,X)
tbl\t\tdc.w\t0
\t\tdc.w\tcompA
\t\tdc.w\tcompB
compA\t\tsec
\t\tsbc\t#32
\t\tbpl\ta1
\t\tlda\t#0
a1\t\tsta\t$12
\t\trts
compB\t\tcmp\t#40
\t\tbcc\tb1
\t\tlda\t#39
b1\t\tsta\t$14
\t\trts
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
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm127_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        code = [re.sub(r"\s*;.*$", "", l) for l in text.splitlines()]
        if not any(re.search(r"\bsbc\s+#\$20\b", l, re.I) for l in code):
            fails.append("compA's `sbc #32` not decoded 8-bit: %r"
                         % [l.strip() for l in code if re.search(r"\bsbc\b", l, re.I)])
        if not any(re.search(r"\bcmp\s+#\$28\b", l, re.I) for l in code):
            fails.append("compB's `cmp #40` not decoded 8-bit: %r"
                         % [l.strip() for l in code if re.search(r"\bcmp\b", l, re.I)])
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        elif [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
            fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: jump-table targets traced in the dispatch's state")
    return 0


if __name__ == "__main__":
    sys.exit(main())
