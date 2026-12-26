#!/usr/bin/env python3
"""A cross-segment BRL's reference must survive a decompile.  Audit 2026-10-24
(regression from GSOS61-36); record shape since ledger ASM-156.

GSOS61-36 made a cross-segment BRL stay a BRL (opcode $82) instead of rewriting
it to a JMP.  It carried the target as a 2-byte cINTERSEG on the operand, which
the linker told from a data word only by the $82 in front of it; ASM-156 writes
a RELEXPR (origin 2) naming the target instead.  deasmiigs must print the
operand so that the reassembly carries the same record: once it printed a bare
displacement (`brl *+3`), and `reloc_fidelity` lost 248 records.

The fixture states the target the way an old decompile did, `brl
&SEGREF(Target,$0002)`; asmiigs writes that against Target, an EXPORT name, as
`Target+2`.  Asserted: the object has a RELEXPR on the BRL operand and no 2-byte
INTERSEG there; the decompile spells it `brl Target+2`; the reassembled object
has the identical relocation and expression records; and the negative control
(a plain displacement) really loses the RELEXPR.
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
 LONGA OFF
 LONGI OFF
Caller PROC EXPORT
 JSR  !&SEGREF(Target,$0000)
 BRL  &SEGREF(Target,$0002)
 RTS
 ENDP
Target PROC EXPORT
 RTS
 RTS
 ENDP
"""

# PushLabel Target, Value 2, Add, End: the BRL's RELEXPR expression.
BRL_EXPR = "83065461726765748102000000" + "0100"


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def records(a, path):
    return (omf_sites.parse_sites(omf_sites.dump_text(a.dumpiigs, path)),
            omf_sites.expr_records(path))


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "deasmiigs", "dumpiigs"):
        ap.add_argument("--" + t, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as td:
        def p(n):
            return os.path.join(td, n)
        with open(p("brl.s"), "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([a.asmiigs, p("brl.s"), "-o", p("brl.omf")])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        sites, exprs = orig = records(a, p("brl.omf"))
        # JSR operand at +1 (an INTERSEG) and BRL operand at +4 of the first segment.
        brl = [e for e in exprs if e[1] == 4 and e[2] == 0xEE and e[4] == 2]
        if (list(sites) != [(1, 1)] or len(brl) != 1 or
                not brl[0][5].startswith(BRL_EXPR)):
            print("FAIL: the BRL operand is not one RELEXPR (origin 2) for Target+2, "
                  "or has an INTERSEG: sites %r exprs %r" % (sites, exprs))
            return 1
        r = run([a.deasmiigs, p("brl.omf"), "-o", p("rec.s")])
        if r.returncode != 0:
            print("FAIL: deasmiigs failed\n" + r.stdout[-1500:] + r.stderr[-1500:])
            return 1
        text = open(p("rec.s"), encoding="utf-8", errors="replace").read()
        if not re.search(r"(?i)\bbrl\s+Target\+2\b", text):
            print("FAIL: the BRL operand was not spelled Target+2:")
            for ln in text.splitlines():
                if re.search(r"(?i)\b(brl|jsr)\b", ln):
                    print("    " + ln.rstrip())
            return 1
        r = run([a.asmiigs, p("rec.s"), "-o", p("rec.omf")])
        if r.returncode != 0:
            print("FAIL: recovered source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        back = records(a, p("rec.omf"))
        if back != orig:
            print("FAIL: records differ after round trip\n  original %r\n  back     %r"
                  % (orig, back))
            return 1
        # Negative control: the displacement spelling loses the RELEXPR.
        planted = re.sub(r"(?i)\bbrl\s+Target\+2\b", "brl  *+3", text, count=1)
        if planted == text:
            print("FAIL: negative control could not plant its edit")
            return 1
        with open(p("pl.s"), "w", newline="\n") as fh:
            fh.write(planted)
        run([a.asmiigs, p("pl.s"), "-o", p("pl.omf")])
        pl = records(a, p("pl.omf"))
        if pl[0] != sites or any(e[2] == 0xEE for e in pl[1]):
            print("FAIL: negative control did not lose exactly the BRL record: %r" % (pl,))
            return 1
    print("PASS: a cross-segment BRL's RELEXPR survives a decompile; "
          "the displacement spelling is detected as a lost record")
    return 0


if __name__ == "__main__":
    sys.exit(main())
