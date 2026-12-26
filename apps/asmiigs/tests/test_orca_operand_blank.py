#!/usr/bin/env python3
"""ORCA/M operand and comment fields.  Ledger ASM-198.

ORCA/M 2.0 p. 315: "In-line comments can start in any column past the first
space after the operand field."  p. 25: "There must be at least one space
between the operand (or op code, if there is no operand) and the comment ...
Some assemblers require semi-colons before the comment; ORCA does not."  So in
an ORCA/M file the first blank outside a string ends the operand, and there is
no BLANKS switch to change that.  pp. 26, 307: `*`, `;` or `!` in column one
makes the line a comment.

asmiigs kept a comment that began with a digit, a sign or a parenthesis as part
of the operand (its blank/tab heuristics treat those as more operand), and took
a column-one `!` for a statement.  ORCA's own Asm65816 2.1.0 sources hit both:
DirectPage's `!` lines, and Asm.asm's `DO<TAB>AND<TAB>     7 - global label`,
which passed `AND 7 - global label` to the DO macro.

MPW keeps its own rules (BLANKS ON by default, MPW 3.0), and MPW's IF, ELSEIF
and WHILE (pp. 176-179) keep MPW's operand grammar wherever they appear.

Dialect: an ORCA file here has START/END, an MPW file PROC/ENDP.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile


def orca(body: str, head: str = "") -> str:
    return head + "main     start\n         longa off\n         longi off\n" + body + "         end\n"


def mpw(body: str) -> str:
    return "main     proc\n" + body + "         endp\n         end\n"


# ORCA/M 2.0 p. 335: MACRO is valid only in a macro file, so the macro comes in by
# MCOPY (p. 351), as Asm.asm's DO macro does from ASM.MAC.
MAC_FILE = ("m1.mac", "         macro\n"
                      "&l       m1    &a\n"
                      "x&a      equ   5\n"
                      "         mend\n")

# (name, file, source, expected flat-binary bytes or None for "must fail", pattern that must appear)
CASES = [
    ("ORCA: '!' in column one is a comment line",
     "a.asm", "! a bang comment line\n" + orca("         rtl\n"), "6B", None),
    ("ORCA: a comment starting with a sign ends the operand (instruction)",
     "b.asm", orca("         lda   #1 +2 bump\n         rtl\n"), "A9016B", None),
    ("ORCA: a comment starting with a digit ends the operand (DC)",
     "c.asm", orca("         dc    i1'5'      7 - comment\n"), "05", None),
    ("ORCA: a comment starting with a parenthesis ends the operand",
     "d.asm", orca("         lda   #4  (x) note\n         rtl\n"), "A9046B", None),
    ("ORCA: a macro call's operand ends at the blank (ORCA Asm.asm's DO case)",
     "e.asm", orca("         m1\ta\t     7 - global label\n         dc    i1'xa'\n",
                    "         mcopy m1.mac\n"), "05", None),
    ("ORCA: a blank inside a string stays in the operand",
     "f.asm", orca("         dc    c'a b'   + comment\n"), "612062", None),
    ("ORCA file: MPW's IF bool-expr GOTO keeps its whole operand",
     "g.asm", "one      equ   1\n" + orca("         if    one goto .skip\n         brk\n"
                                       ".skip\n         rtl\n"), "6B", None),
    ("MPW: '!' in column one is not a comment",
     "h.aii", "! not a comment\n" + mpw("         rtl\n"), None, r"error"),
    ("MPW: BLANKS ON (the default) keeps the blank-separated expression",
     "i.aii", mpw("         dc.b  1 + 2\n"), "03", None),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm198_") as td:
        for name, fn, src, want, must in CASES:
            s = os.path.join(td, fn)
            out = s + ".bin"
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            with open(os.path.join(td, MAC_FILE[0]), "w", newline="\n") as fh:
                fh.write(MAC_FILE[1])
            r = subprocess.run([asm, "--format", "bin", s, "-o", out], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            bad = []
            if want is None:
                if r.returncode == 0:
                    bad.append("rc 0, want failure")
            else:
                got = open(out, "rb").read().hex().upper() if os.path.isfile(out) else None
                if r.returncode != 0:
                    bad.append("rc %d, want 0" % r.returncode)
                if got != want:
                    bad.append("bytes %s, want %s" % (got, want))
            if must and not re.search(must, o):
                bad.append("missing /%s/" % must)
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-400:]))
            else:
                print("  PASS  " + name)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: ORCA operands end at the first unquoted blank; MPW keeps its rules")
    return 0


if __name__ == "__main__":
    sys.exit(main())