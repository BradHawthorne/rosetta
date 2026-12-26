#!/usr/bin/env python3
"""ORCA/M `~` in a symbolic variable name.  Ledger ASM-212.

Assembler Reference pp. 24-25: a label starts with a letter, tilde or
underscore; "The remaining characters can be alphabetic..., numeric... or the
underscore character or tilde."  p. 26: variables "are coded like a label, but
begin with the & character."  ORCA's own ~SETM / ~RESTM keep the caller's
register widths in GBLB &~LA / &~LI.  asmiigs read `&~LA` as an empty name in a
macro AIF (always taken) and AIF &~Q=0 as false, so ~RESTM emitted SEP #$30
after a toolbox call made in long mode and short-mode code after ~RESTM stayed
long, rc 0.  Bytes are compared.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SUMMARY = "ORCA/M &~name variables (bytes checked)"
SETM = """         macro
&lab     ~setm
&lab     anop
         aif   c:&~la,.b
         gblb  &~la
         gblb  &~li
.b
&~la     setb  s:longa
&~li     setb  s:longi
         aif   s:longa.and.s:longi,.a
         rep   #32*(.not.&~la)+16*(.not.&~li)
         longa on
         longi on
.a
         mend
         macro
&lab     ~restm
&lab     anop
         aif   (&~la+&~li)=2,.i
         sep   #32*(.not.&~la)+16*(.not.&~li)
         aif   &~la,.h
         longa off
.h
         aif   &~li,.i
         longi off
.i
         mend
"""


def tm(decl: str, body: str) -> str:
    return ("         macro\n&lab     tm\n" + decl + body + "         mend\n"
            "main     start\n         tm\n         end\n")


AIF_H = "         aif   &{v},.h\n         dc    i1'$aa'\n.h\n         dc    i1'$bb'\n"
CASES = [
    ("AIF &~ZZ with &~ZZ = 0 falls through",
     tm("         gblb  &~zz\n&~zz     setb  0\n", AIF_H.format(v="~zz")), "AABB", 0),
    ("AIF &~ZZ with &~ZZ = 1 branches",
     tm("         gblb  &~zz\n&~zz     setb  1\n", AIF_H.format(v="~zz")), "BB", 0),
    ("AIF &Z~Z (tilde inside the name)",
     tm("         gblb  &z~z\n&z~z     setb  0\n", AIF_H.format(v="z~z")), "AABB", 0),
    ("AIF &~Q=0 and (&~Q+1)=1 branch",
     tm("         lcla  &~q\n&~q      seta  0\n",
        "         aif   &~q=0,.h\n         dc    i1'$aa'\n.h\n"
        "         aif   (&~q+1)=1,.k\n         dc    i1'$cc'\n.k\n         dc    i1'$bb'\n"), "BB", 0),
    ("DC I1'&~Q' substitutes", tm("         lcla  &~q\n&~q      seta  7\n", "         dc    i1'&~q'\n"), "07", 0),
    ("~SETM/~RESTM in long mode emit nothing",
     SETM + "main     start\n         longa on\n         longi on\n         ~setm\n         ~restm\n"
     "         lda   #1\n         end\n", "A90100", 0),
    ("~SETM/~RESTM from short mode restore SEP and LONGA OFF",
     SETM + "main     start\n         longa off\n         longi off\n         ~setm\n         lda   #1\n"
     "         ~restm\n         lda   #1\n         end\n", "C230A90100E230A901", 0),
]
def run(asm: str, cases) -> int:
    fails = []
    for name, src, want, want_rc in cases:
        with tempfile.TemporaryDirectory(prefix="asmdc_") as td:
            path = os.path.join(td, "m.asm")
            with open(path, "w", newline="\n") as fh:
                fh.write(src)
            out = path + ".bin"
            r = subprocess.run([asm, "--format", "bin", path, "-o", out], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            got = open(out, "rb").read().hex().upper() if os.path.isfile(out) else None
            bad = []
            if want_rc == 0:
                if got != want:
                    bad.append("bytes %s, want %s" % (got, want))
                if r.returncode != 0:
                    bad.append("rc %d, want 0" % r.returncode)
                if "warning" in o.lower():
                    bad.append("unexpected warning")
            else:
                if r.returncode == 0:
                    bad.append("rc 0, want an error")
                if want not in o:
                    bad.append("diagnostic lacks %r" % want)
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-400:]))
            else:
                print("  PASS  " + name)
    for f in fails:
        print("FAIL: " + f)
    return 1 if fails else 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    rc = run(os.path.abspath(ap.parse_args().asmiigs), CASES)
    if rc == 0:
        print("PASS: " + SUMMARY)
    return rc


if __name__ == "__main__":
    sys.exit(main())