#!/usr/bin/env python3
"""A `$`-number or `(` comment after a TAB on a DC line ends the operand list.  Ledger ASM-109.

GSToolbox/ControlMgr/ControlMgr.asm, the tool's function table:

    dc.L CMUnloadSegments-1<TAB>$38  (added May 15, 1989)

The comment opens with the function number in hex.  A7 (asmiigs_dc_operand_ends_at_blank)
ends the operand at a tab when a DIGIT follows a complete term; `$` and `(` still read as an
expression continuing, so the comment's comma made `1989)` a second DC.L value.  The table
grew by one long, `(ENDFPT-FPT)/4` read $41 where Apple's TOOL016 has $40, and the whole
`main` segment moved by 4 bytes.  After a complete term (an identifier, a number or `)`),
a term that follows a blank with no operator between cannot continue the expression.

Checks: `dc.l a-1<TAB>$38  (added May 15, 1989)` and `dc.l b-1<TAB>(x, 3)` assemble to the
same code as the lines without their comments, with no diagnostics.

usage: ASMIIGS_BIN=... test_dc_tab_comment_hex.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\tmachine m65816
\tlonga on
p\tproc
tbl\tdc.l a-1{c1}
\tdc.l b-1{c2}
\tDC.W a{c3}
a\trtl
b\trtl
\tendp
\tend
"""


def build(td, tag, c1, c2, c3):
    p = os.path.join(td, tag + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(SRC.format(c1=c1, c2=c2, c3=c3))
    out = os.path.join(td, tag + ".omf")
    r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
    code = {n: bytes(d) for n, d in segment_code(out)} if r.returncode == 0 and os.path.exists(out) else None
    return r, code


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="dchex_") as td:
        rc, codec = build(td, "comment", "\t$38  (added May 15, 1989)", "\t(x, 3)", "\t$2D (oct 3, 88)")
        rp, codep = build(td, "plain", "", "", "")
        out = rc.stdout + rc.stderr
        ok = (codec is not None and codep is not None and codec == codep and "Unresolved" not in out
              and "External reference" not in out and "rror" not in out)
        print("%s a `$` or `(` comment after a tab ends a DC operand list%s" % (
            "PASS" if ok else "FAIL", "" if ok else "\n  comment=%r\n  plain=%r\n%s" % (codec, codep, out[:500])))
        # NuMustang Host.aii: `DC.B PCCtrl-...+Host_CA00_code_start and<TAB>$FF`.  The
        # tab follows a word operator, so `$FF` is its operand, not a comment.
        # `or $100` makes the value differ from `a` alone and from the truncated `a and`.
        rt, codet = build(td, "wordop_tab", "", "", " or\t$100")
        rs, codes = build(td, "wordop_space", "", "", " or $100")
        ok2 = codet is not None and codes is not None and codet == codes and codet != codep
        print("%s `a or<TAB>$100` is one expression, as `a or $100`%s" % (
            "PASS" if ok2 else "FAIL", "" if ok2 else "\n  tab=%r\n  space=%r" % (codet, codes)))
        return 0 if ok and ok2 else 1


if __name__ == "__main__":
    sys.exit(main())
