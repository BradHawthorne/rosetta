#!/usr/bin/env python3
"""Labels that cancel do not hide the address beside them.  Ledger ASM-218, ASM-219.

asmiigs decides whether an operand is an address from a scan of its additive
terms.  Two shapes were written as wrong code with no message:

  ASM-218  `dc.w lab-lab2+ext` / `dc.w ext+lab-lab2`, ext an IMPORT: lab and
           lab2 cancel, the operand was taken as a symbol difference, and the
           reference to ext was dropped (plain bytes).
  ASM-219  `dc.w lab2-lab2+other` in seg2, other a label of seg1: written as a
           relocation into seg2 (the leading label's segment), not into seg1.

Oracle: each operand must assemble to the same object, byte for byte, as its
folded spelling (`ext-2`, `other`), which asmiigs already writes correctly.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

# lab at 0, lab2 at 2: lab-lab2 = -2.
IMP = ("seg1     PROC\n         IMPORT ext\nlab      dc.w 5\nlab2     dc.w 6\n"
       "         {op}\n         ENDP\n         END\n")
IMP_CASES = [
    ("dc.w  lab-lab2+ext", "dc.w  ext-2"),
    ("dc.w  ext+lab-lab2", "dc.w  ext-2"),
    ("dc.l  lab-lab2+ext", "dc.l  ext-2"),
    ("lda   #lab-lab2+ext", "lda   #ext-2"),
    ("dc.w  lab2-lab+ext", "dc.w  ext+2"),
]
XSEG = ("seg1     PROC  EXPORT\n         rts\n         EXPORT other\nother    dc.w 5\n         ENDP\n"
        "seg2     PROC\n         rts\nlab2     dc.w 6\n         {op}\n         ENDP\n         END\n")
XSEG_CASES = [
    ("dc.w  lab2-lab2+other", "dc.w  other"),
    ("dc.w  (lab2-lab2)+other", "dc.w  other"),
    ("dc.w  other+lab2-lab2", "dc.w  other"),
    ("dc.w  lab2+other-lab2+1", "dc.w  other+1"),
    ("lda   #lab2-lab2+other", "lda   #other"),
]

ORCA_IMP = ("seg1     start\nlab      dc    i2'5'\nlab2     dc    i2'6'\n"
            "         dc    a'{op}'\n         end\n")
ORCA_IMP_CASES = [("lab-lab2+ext", "ext-2"), ("ext+lab-lab2", "ext-2")]
ORCA_XSEG = ("seg1     start\n         rts\nother    entry\n         dc    i2'5'\n         end\n"
             "seg2     start\n         rts\nlab2     dc    i2'6'\n         dc    a'{op}'\n         end\n")
ORCA_XSEG_CASES = [("lab2-lab2+other", "other"), ("other+lab2-lab2", "other"), ("lab2+other-lab2+1", "other+1")]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        def asm(text, orca=False):
            src, omf = os.path.join(tmp, "t.asm"), os.path.join(tmp, "t.omf")
            if os.path.exists(omf):
                os.remove(omf)
            with open(src, "w", newline="\n") as f:
                f.write(text)
            r = subprocess.run([a.asmiigs] + (["--dialect-orca"] if orca else []) + [src, "-o", omf], capture_output=True, text=True,
                               errors="replace", timeout=60,
                               env=dict(os.environ, SOURCE_DATE_EPOCH="736704707"))
            data = open(omf, "rb").read() if r.returncode == 0 and os.path.exists(omf) else b""
            return r.returncode, data, (r.stdout + r.stderr).strip()

        for tmpl, cases, tag, orca in ((IMP, IMP_CASES, "import", False), (XSEG, XSEG_CASES, "other segment", False),
                                       (ORCA_IMP, ORCA_IMP_CASES, "ORCA import", True),
                                       (ORCA_XSEG, ORCA_XSEG_CASES, "ORCA other segment", True)):
            for op, folded in cases:
                rc1, o1, m1 = asm(tmpl.format(op=op), orca)
                rc2, o2, m2 = asm(tmpl.format(op=folded), orca)
                check(rc1 == 0 and rc2 == 0 and o1 and o1 == o2,
                      "%s: `%s` assembles as `%s`" % (tag, op, folded),
                      "rc %d/%d, objects %s %s %s" % (rc1, rc2, "equal" if o1 == o2 else "differ", m1, m2))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())