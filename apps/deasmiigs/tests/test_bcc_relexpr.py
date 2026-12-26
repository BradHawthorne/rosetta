#!/usr/bin/env python3
"""A short branch into another segment survives a decompile.  Ledger DSM-140.

ListMgr's listmgr.asm declares `ENTRY EndDraw` and later defines `endDraw proc
export`; a `beq endDraw` from the PROC before it is `F0 00` with a RELEXPR of
origin 1 on the displacement (ASM-65), which the linker fills in.  Two deasmiigs
defects lost it, and `deasmiigs_linked_roundtrip` measured 73 of 74:

  (a) where the tracer left the branch in a data run it was printed as
      `DB ...,$F0,$00`, with no expression, so the relinked branch went to the
      next instruction;
  (b) the decompile printed `endDraw PROC EXPORT`, `EXPORT EndDraw` and a label
      `EndDraw`: under CASE OFF one name defined twice (MPW 3.0 Assembler
      Reference pp. 16, 86; ORCA/M "Duplicate label").  asmiigs warned
      MULTIDEF and kept the branch long, so the reassembly grew 2 bytes.

Fixtures: `traced` (the tracer reaches the branch, case b alone) and `data_run`
(the bytes ListMgr has, lda/cmp #2 under LONGA ON after an rtl, which the
tracer leaves as data: cases a and b).  Asserted for each: the decompile
reassembles with no MULTIDEF, prints the branch to endDraw, and the linked code
of the original and of the reassembly is byte-identical.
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
from corpus_roundtrip import segment_code  # noqa: E402

TRACED = """A        PROC EXPORT
         ENTRY EndDraw
         rtl
         lda $01
         beq endDraw
         rtl
         ENDP
endDraw  PROC EXPORT
         nop
         rtl
         ENDP
         END
"""

DATA_RUN = """A        PROC EXPORT
         ENTRY EndDraw
         rtl
         longa on
         lda $01
         cmp #2
         beq endDraw
         jsr A
         rtl
         ENDP
endDraw  PROC EXPORT
         nop
         rtl
         ENDP
         END
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120,
                          errors="replace")


def check(a, td, name, src) -> list[str]:
    def p(ext):
        return os.path.join(td, name + ext)
    fails = []
    with open(p(".s"), "w", newline="\n") as fh:
        fh.write(src)
    r = run([a.asmiigs, p(".s"), "-o", p(".omf")])
    if r.returncode != 0:
        return ["%s: fixture did not assemble: %s" % (name, (r.stdout + r.stderr)[-400:])]
    r = run([a.deasmiigs, p(".omf"), "-o", p(".d.s")])
    if r.returncode != 0 or not os.path.exists(p(".d.s")):
        return ["%s: deasmiigs failed: %s" % (name, (r.stdout + r.stderr)[-400:])]
    text = open(p(".d.s"), encoding="utf-8", errors="replace").read()
    code = [ln.split(";")[0].strip() for ln in text.splitlines()]
    if not any(re.fullmatch(r"beq\s+endDraw", ln, re.I) for ln in code):
        fails.append("%s: the decompile does not print beq endDraw" % name)
    if any(re.fullmatch(r"db\s+.*\$F0,\$00.*", ln, re.I) for ln in code):
        fails.append("%s: the branch is still a DB run" % name)
    r = run([a.asmiigs, p(".d.s"), "-o", p(".rt.omf")])
    if r.returncode != 0:
        return fails + ["%s: the decompile did not reassemble: %s"
                        % (name, (r.stdout + r.stderr)[-400:])]
    if "MULTIDEF" in r.stdout + r.stderr:
        fails.append("%s: the decompile defines a name twice: %s"
                     % (name, (r.stdout + r.stderr).strip()[:300]))
    for src_obj, out in ((p(".omf"), p(".a.lnk")), (p(".rt.omf"), p(".b.lnk"))):
        r = run([a.linkiigs, src_obj, "-o", out])
        if r.returncode != 0:
            return fails + ["%s: link of %s failed: %s"
                            % (name, os.path.basename(src_obj), (r.stdout + r.stderr)[-300:])]
    ca, cb = segment_code(p(".a.lnk")), segment_code(p(".b.lnk"))
    if not ca or not cb:
        return fails + ["%s: a linked file is unreadable" % name]
    ba, bb = b"".join(d for _, d in ca), b"".join(d for _, d in cb)
    if ba != bb:
        fails.append("%s: linked code differs: %s vs %s" % (name, ba.hex(), bb.hex()))
    return fails


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "deasmiigs", "linkiigs"):
        ap.add_argument("--" + t, required=True)
    a = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory() as td:
        for name, src in (("traced", TRACED), ("data_run", DATA_RUN)):
            f = check(a, td, name, src)
            print("  %s  %s" % ("FAIL" if f else "PASS", name))
            fails += f
    if fails:
        print("FAIL:\n  " + "\n  ".join(fails))
        return 1
    print("PASS: a cross-segment short branch keeps its record and its name is defined once")
    return 0


if __name__ == "__main__":
    sys.exit(main())
