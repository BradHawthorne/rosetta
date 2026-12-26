#!/usr/bin/env python3
"""ORCA/M MNOTE and MERR, per dialect.  Ledger ASM-196.

ORCA/M 2.0 p. 353 (CPW for APW): `MNOTE string[,expression]` -- the message
is printed as a separate line; the number, if present, is "a severity code for
an error", and the maximum error level found is reported at the end.  p. 330:
MERR is the maximum error level tolerated for the program to be linked after
the assembly; the default is zero.  p. 410: when the level found is greater
than merr, the shell does not call the next program.  The object itself is
written: p. 116 (ASMLG) links "the resulting object file" only when the level
is within merr, levels 2-16 are recoverable (p. 471), and only a terminal error
aborts an assembly (pp. 117, 478).  So asmiigs writes the object and exits 1,
which stops a make or script before its link.  The manual's own
example (p. 347, a macro using AIF) is `mnote "Must be floating point",16`.

asmiigs used to take MNOTE for WRITELN and print nothing, read the LEADING
token as the severity (so `mnote 'x',16` was level 0), and called MERR an
unknown instruction.  MPW 3.0 has neither directive: in an MPW file each is an
error, as ASM-191 does for AIF/AGO.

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
    return head + "main     start\n" + body + "         rtl\n         end\n"


def mpw(body: str) -> str:
    return "main     proc\n" + body + "         rtl\n         endp\n         end\n"


CASES = [
    ("ORCA: a note with no level prints and assembles",
     "a.asm", orca("         mnote 'just a note'\n"), 0,
     [r"(?m)^just a note$"], [r"\berror:"]),
    ("ORCA: level 4 above the default MERR 0 fails, at the MNOTE",
     "b.asm", orca("         mnote 'Error!',4\n"), 1,
     [r"MNOTE: Error! \(error level 4\)",
      r"b\.asm:2: error: maximum error level 4 \(this MNOTE\) exceeds MERR 0: the object is "
      r"written, but ORCA/M does not go on to the link \(ORCA/M 2\.0 pp\. 116, 330, 353, 410\)"], []),
    ("ORCA: MERR 4 tolerates level 4",
     "c.asm", orca("         mnote 'Error!',4\n", "         merr  4\n"), 0,
     [r"MNOTE: Error! \(error level 4\)"], [r"\berror:"]),
    ("ORCA: MERR 4 does not tolerate level 8",
     "d.asm", orca("         mnote 'worse',8\n", "         merr  4\n"), 1,
     [r"d\.asm:3: error: maximum error level 8 \(this MNOTE\) exceeds MERR 4"], []),
    ("ORCA: the manual's p. 347 example, level 16, double-quoted",
     "e.asm", orca("         mnote \"Must be floating point\",16\n"), 1,
     [r"MNOTE: Must be floating point \(error level 16\)", r"exceeds MERR 0"], []),
    ("ORCA: the highest level is the one reported",
     "f.asm", orca("         mnote 'one',2\n         mnote 'two',8\n         mnote 'three',4\n"), 1,
     [r"f\.asm:3: error: maximum error level 8"], []),
    ("ORCA: MERR out of range is an error",
     "g.asm", orca("", "         merr  300\n"), 1,
     [r"MERR needs an absolute expression of one byte, 0-255 \(ORCA/M 2\.0 p\. 330\)"], []),
    ("ORCA: the old severity-first spelling is not MNOTE syntax",
     "h.asm", orca("         mnote 16,'fatal'\n"), 1,
     [r"MNOTE needs a string.*MNOTE string\[,expression\]"], []),
    ("MPW: MNOTE is not a directive",
     "i.aii", mpw("         mnote 'x'\n"), 1,
     [r"MNOTE is not an MPW IIGS directive"], []),
    ("MPW: MERR is not a directive",
     "j.aii", "         merr  4\n" + mpw(""), 1,
     [r"MERR is not an MPW IIGS directive"], []),
]


# The object is written for every MERR outcome (ORCA/M p. 116); a real error
# (a bad MERR operand, bad MNOTE syntax, either directive in MPW) writes none.
WANT_OBJECT = {"a.asm", "b.asm", "c.asm", "d.asm", "e.asm", "f.asm"}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm196_") as td:
        for name, fn, src, want_rc, must, mustnot in CASES:
            s = os.path.join(td, fn)
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = subprocess.run([asm, s, "-o", s + ".omf"], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            bad = []
            if (r.returncode != 0) != (want_rc != 0):
                bad.append("rc %d, want %s" % (r.returncode, "failure" if want_rc else "0"))
            bad += ["missing /%s/" % p for p in must if not re.search(p, o)]
            bad += ["unexpected /%s/" % p for p in mustnot if re.search(p, o)]
            has_obj = os.path.isfile(s + ".omf") and os.path.getsize(s + ".omf") > 0
            if has_obj != (fn in WANT_OBJECT):
                bad.append("object %s, want %s" % ("written" if has_obj else "absent",
                                                   "written" if fn in WANT_OBJECT else "absent"))
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-500:]))
            else:
                print("  PASS  " + name)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: MNOTE and MERR follow ORCA/M; MPW has neither")
    return 0


if __name__ == "__main__":
    sys.exit(main())