#!/usr/bin/env python3
"""A comment after a TAB on a DC line ends the operand list, whatever it contains (MenuMgr/popupproc.asm:611).

First-principles unit A7 (gsos61 blocker register).

    DC.W do_StateChange<TAB>19 ctlWindStateChange, tells us state of control changed

The line is `DC.W label`, then a tab, then the message number and text as a COMMENT.  The operand list scanner kept going
after the tab and read `19 ctlWindStateChange, tells us ...` as more operands (comma-separated), so `tells` became an
unresolved external.  An operand field ends at the first blank outside quotes and parentheses; what follows is a comment.
The same line with a comma-free comment already worked, so the two sources must assemble to identical code.

usage: ASMIIGS_BIN=... test_dc_operand_ends_at_blank.py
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
tbl\tDC.W do_x\t19 ctlWindStateChange{c1}
\tDC.W do_y\t20 note{c2}
\tDC.W do_x, do_y
do_x\trts
do_y\trts
\tendp
\tend
"""


def build(td, tag, c1, c2):
    p = os.path.join(td, tag + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(SRC.format(c1=c1, c2=c2))
    out = os.path.join(td, tag + ".omf")
    r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
    code = {n: bytes(d) for n, d in segment_code(out)} if r.returncode == 0 and os.path.exists(out) else None
    return r, code


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="dcblank_") as td:
        rc, codec = build(td, "comma", ", tells us state of control changed", ", and (parenthesised) text, too")
        rp, codep = build(td, "plain", " tells us state of control changed", " and text too")
        out = rc.stdout + rc.stderr
        ok = (codec is not None and codep is not None and codec == codep and "Unresolved" not in out
              and "External reference" not in out)
        print("%s a DC operand list ends at the first blank; a comment with commas after it is a comment%s" % (
            "PASS" if ok else "FAIL", "" if ok else "\n  code=%r\n  plain=%r\n%s" % (codec, codep, out[:500])))
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
