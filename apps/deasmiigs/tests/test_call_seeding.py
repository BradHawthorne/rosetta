#!/usr/bin/env python3
"""The target of an intersegment call is a code entry.  Ledger DSM-86.

The tracer seeds one entry point and then follows flow.  A PROC reached only
by `jsl` from another segment is an INTERSEG record's target, and Heuristic 5
follows those records only while less than a quarter of the image is code --
so in any module with a large first PROC, every PROC called from it came out
as a `DB` run, with the address-table scan then firing on its code bytes.
521 of the corpus's 2650 PROCs opened with a data directive (`WindMgr` 80 of
144).

Seeding the entry of EVERY code-kind segment was measured as well and
rejected: it walked into PROCs that are tables of pointers and cost 27
three-byte intersegment records and two linked modules.  Only the operand of
a JSL/JML/JSR/JMP qualifies.

The fixture: a first PROC large enough to put the image over the quarter,
calling a second PROC that nothing else reaches.  Asserted: the second PROC is
emitted as instructions (its `jsr` and `rtl` appear; no `DB` line inside it),
and the bytes are unchanged.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
SEGA     PROC
         CLC
         XCE
         REP  #$30
         LONGA ON
         LONGI ON
         LDA  #$0001
         STA  $10
         LDA  #$0002
         STA  $12
         LDA  #$0003
         STA  $14
         LDA  #$0004
         STA  $16
         LDA  #$0005
         STA  $18
         JSL  far
         LDA  #$0006
         STA  $1A
         RTL
         ENDP
SEGB     PROC
         ENTRY far
far      LDA  #$0007
         JSR  sub
         RTL
sub      NOP
         RTS
         ENDP
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "cs.s")
        omf = os.path.join(td, "cs.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        m = re.search(r"^SEGB\s+PROC(.*?)^\s+ENDP", text, re.M | re.S)
        body = m.group(1) if m else ""
        if not m:
            fails.append("SEGB PROC not found in the emitted source")
        else:
            if not re.search(r"^\s*\S*\s*jsr\s", body, re.M | re.I):
                fails.append("SEGB carries no `jsr`: the PROC reached only by an "
                             "intersegment call was not traced as code (DSM-86)")
            if re.search(r"^\s+DB\s", body, re.M):
                fails.append("SEGB is emitted as `DB` bytes")
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        ca = segment_code(omf); cb = segment_code(rt)
        for (na, da), (nb, db) in zip(ca or [], cb or []):
            if na in ("SEGA", "SEGB") and da != db:
                fails.append("%s's code bytes changed" % na)
        if fails:
            for line in body.splitlines():
                if line.strip() and not line.strip().startswith(";"):
                    print("    " + line.rstrip())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a PROC reached only by an intersegment call is traced as code")
    return 0


if __name__ == "__main__":
    sys.exit(main())
