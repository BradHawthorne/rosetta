#!/usr/bin/env python3
"""A relocated `(abs,X)` / `(abs)` operand whose target is mid-instruction keeps its record.  Ledger DSM-99.

Apple's LaserWriter driver (lw.asm, BadReduce and JobDialog) dispatches with

        asl  a
        tax
        jmp  (Action-2,x)        ; Action-2 is inside this jmp's own operand
Action  DC.W C_OkEvent

The target of the cRELOC is not an instruction boundary, so deasmiigs names it
with an orphan equate (`data_00159A EQU $00DA`).  An equate is absolute to the
assembler: `jmp (data_00159A,X)` reassembled with no relocation record, and
both LW sites were lost.  AM_ABSOLUTE_X already spells such a target as a
landable anchor plus delta (DSM-33); the indirect modes did not.

Checks, on a relocatable segment assembled from the source below, decoded
native and reassembled:
  - the `jmp (Action-2,x)` and `jmp (Ptr-1)` relocation sites both survive;
  - neither operand is spelled with an orphan EQU name;
  - the code bytes are unchanged.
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
Disp\t\tPROC\tEXPORT
\t\tasl\ta
\t\ttax
\t\tjmp\t(Action-2,x)
Action\t\tDC.W\tFirst
\t\tDC.W\tSecond
First\t\tlda\t#1
\t\tjmp\t(Ptr-1)
Ptr\t\tDC.W\tSecond
Second\t\trts
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120, errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"))
    import omf_sites  # noqa: E402
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm99_") as td:
        src, omf = os.path.join(td, "t.asm"), os.path.join(td, "t.omf")
        open(src, "w", newline="\n").write(SRC)
        r = run([a.asmiigs, src, "-o", omf])
        if r.returncode:
            print("FAIL: assemble\n" + r.stdout + r.stderr)
            return 1
        orig = omf_sites.reloc_sites(a.dumpiigs, omf)
        # jmp (Action-2,x) operand at +3, jmp (Ptr-1) operand at +$0D.
        want = [(1, 0x03), (1, 0x0D)]
        for s in want:
            if s not in orig:
                print("FAIL: fixture has no record at %r: %r" % (s, sorted(orig)))
                return 1
        out, rt = os.path.join(td, "t.s"), os.path.join(td, "t.rt.omf")
        r = run([a.deasmiigs, omf, "-o", out, "--native", "--longa", "--longi"])
        if r.returncode:
            print("FAIL: deasmiigs\n" + (r.stderr or r.stdout)[-800:])
            return 1
        r = run([a.asmiigs, out, "-o", rt])
        if r.returncode:
            print("FAIL: reassemble\n" + (r.stderr or r.stdout)[-800:])
            return 1
        _c, missing, _ad, wrong = omf_sites.compare(orig, omf_sites.reloc_sites(a.dumpiigs, rt))
        for s in want:
            if s in missing or s in wrong:
                fails.append("relocation site %r lost" % (s,))
        text = open(out, encoding="latin-1").read()
        orphans = set(re.findall(r"^(\w+)\s+EQU\s+\$", text, re.M))
        for m in re.finditer(r"\bjmp\s+\((\w+)", text, re.I):
            if m.group(1) in orphans:
                fails.append("jmp operand uses orphan equate %s" % m.group(1))
        if [x[1] for x in segment_code(omf)] != [x[1] for x in segment_code(rt)]:
            fails.append("code bytes changed")
        print("  emitted:", " | ".join(l.strip() for l in text.splitlines() if re.search(r"\bjmp\s+\(", l, re.I)))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: relocated indirect operands with mid-instruction targets keep their records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
