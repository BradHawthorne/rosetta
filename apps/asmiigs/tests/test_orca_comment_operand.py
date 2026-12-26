#!/usr/bin/env python3
"""An ORCA free-form trailing comment must not decide relocatability.  Ledger ASM-29.

ORCA/M source carries its comment in a fourth, free-form field with no `;`:

    GrayRgn<TAB>equ rgnptr2+4<TAB>192 $C0 Handle of desktop region.

The parser's tab-comment heuristic keeps a tab whose following token starts with
a DIGIT, so all of `192 $C0 Handle of desktop region.` reached the expression
evaluator as operand text.  `parse_expr` stops at the tab, so the VALUE was
always right ($C0) -- but the relocatability fold in `expr_evaluate` scanned the
WHOLE string, and the prose word `desktop` matched WindMgr's own `Desktop PROC`.
A direct-page constant therefore came out RELOCATABLE, in the code segment that
happened to own the word.

Two consequences, one loud and one silent:

  * loud -- the one-byte-DP guard rejected 93 `lda [GrayRgn]` operands in
    untouched Apple source (windmgr.asm), so the module did not assemble at all;
  * silent -- where the operand was NOT direct-page, a relocation was attached
    to a value that is an absolute constant.  `ldx #ctlNotifyMultiPart` (18) and
    `cmp #endTools-toolTable` ($2D) both shipped with a relocation record, and a
    1-byte `stz <PageRectL` carried a `size=1` cINTERSEG -- a record that cannot
    legally exist, since the loader would write the low byte of a load address
    over a direct-page offset.

It is also a PASS-2-ONLY defect, which is why nothing caught it: `Desktop` is
2600 lines below the equate, so pass 1 sees an undefined word and gets the right
answer.  The two passes then disagreed about the same text.

Both cases are asserted here through the one-byte-DP guard, which is the
observation that distinguishes an absolute equate from a relocatable one without
having to parse OMF: the guard rejects the relocatable spelling and accepts the
absolute one.  A neighbouring equate with NO trailing comment is asserted too,
so the test cannot be satisfied by an assembler that simply stopped classifying
anything as relocatable.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

TAB = "\t"

# `Desktop` is a real relocatable PROC label defined AFTER both equates, exactly
# as WindMgr defines it -- that ordering is what made the defect pass-2-only.
SRC = "\n".join([
    "         MACHINE 65816",
    "         LONGA ON",
    "         LONGI ON",
    "rgnptr2  EQU $B8",
    "head     EQU $10",
    "tail     EQU $3D",
    # (1) the WindMgr shape: a DP equate chain whose comment names a PROC.
    "GrayRgn  EQU rgnptr2+4" + TAB + "192 $C0 Handle of desktop region.",
    # (2) the label-difference shape: `A-B` is an absolute constant, and the
    #     comment must not add a third relocatable term that defeats the fold.
    "SpanDP   EQU tail-head" + TAB + "45 bytes, see desktop notes above.",
    # (3) control: same value, no trailing comment.  Must behave identically.
    "PlainDP  EQU rgnptr2+4",
    "         START",
    "         LDA [GrayRgn]",
    "         LDA [SpanDP]",
    "         LDA [PlainDP]",
    "         RTS",
    "         END",
    "Desktop  PROC",
    "         RTS",
    "         ENDP",
    "",
])

# lda [dp] is $A7; the operand byte is the direct-page offset itself.
EXPECT_BYTES = {
    "GrayRgn": "A7BC",     # $B8 + 4
    "SpanDP":  "A72D",     # $3D - $10
    "PlainDP": "A7BC",
}


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "orca_comment.s")
        with open(s, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        obj = os.path.join(td, "orca_comment.omf")
        lst = os.path.join(td, "orca_comment.lst")
        r = subprocess.run([ASM, s, "-o", obj, "-l", lst],
                           capture_output=True, text=True, timeout=120)
        out = r.stdout + r.stderr

        # The pre-fix build failed here with
        #   "[dp] takes a one-byte direct-page offset, but 'GrayRgn' is a
        #    relocatable symbol"
        check("assembles", r.returncode == 0, "rc=%d" % r.returncode)
        check("no direct-page relocatability rejection",
              "one-byte direct-page offset" not in out,
              [l for l in out.splitlines() if "direct-page" in l][:2])

        try:
            listing = open(lst, "r", encoding="utf-8", errors="replace").read()
        except OSError as exc:
            check("listing was written", False, exc)
            listing = ""

        for name, want in EXPECT_BYTES.items():
            row = [l for l in listing.splitlines()
                   if re.search(r"LDA\s+\[%s\]" % name, l, re.I)]
            got = re.sub(r"\s+", "", row[0]).upper() if row else ""
            check("LDA [%s] emits %s (absolute DP offset)" % (name, want),
                  bool(row) and want in got, got[:48] or "line not in listing")

    print()
    if failures:
        print("FAIL: orca_comment_operand - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: orca_comment_operand - a trailing ORCA comment no longer "
          "decides relocatability")
    return 0


if __name__ == "__main__":
    sys.exit(main())
