#!/usr/bin/env python3
"""ORCA/M dotted macro names.  Ledger ASM-203.

ORCA/M 2.0 p. 335: "The macro name may be any sequence of keyboard characters
except blanks or the & character."  ORCA's own macros use it: Asm65816 2.1.0
Asm.mac defines ~LDA and ~LDA.H, ~OP and ~OP.H, ~STA and ~STA.H, and ADD4
calls the .H ones for the high word.  asmiigs stopped a name at the dot, so
`&LAB ~LDA.H &OP` defined ~LDA with parameters `.H &OP`, and `~LDA.H foo`
assembled `LDA .H` with rc 0.  That is silent wrong code, so every case here
compares the assembled bytes, not the exit status.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

MAC = "".join("         macro\n%s\n%s         mend\n" % (proto, "".join("%s\n" % b for b in body))
              for proto, body in [
    ("&lab     ~lda &op", ["&lab     lda &op"]),
    ("&lab     ~lda.h &op", ["&lab     lda &op+2"]),
    ("&lab     ~sta &op", ["&lab     sta &op"]),
    ("&lab     ~sta.h &op", ["&lab     sta &op+2"]),
    ("&lab     ~op &opc,&opr", ["&lab     &opc &opr"]),
    ("&lab     ~op.h &opc,&opr", ["&lab     &opc &opr+2"]),
    ("&lab     outer &a", ["&lab     ~lda.h &a"]),
    ("&lab     add4 &m1,&m2,&m3", ["&lab     clc", "         ~lda &m1", "         ~op adc,&m2",
                                   "         ~sta &m3", "         ~lda.h &m1", "         ~op.h adc,&m2",
                                   "         ~sta.h &m3"]),
    ("&lab     op.&o &v", ["&lab     &o &v"]),
])

CALLS = ("         ~lda.h foo\n         ~lda foo\n         outer foo\n         rtl\n"
         "foo      ds 4\n         end\n")
# foo is at $0A: LDA foo+2, LDA foo, LDA foo+2 (through OUTER), RTL, 4 bytes.
CALLS_BYTES = "AD0C00" "AD0A00" "AD0C00" "6B" "00000000"

ADD4 = ("         longa on\n         add4 a,b,c\n         rtl\n"
        "a        ds 4\nb        ds 4\nc        ds 4\n         end\n")
# a=$14 b=$18 c=$1C: CLC; LDA a; ADC b; STA c; LDA a+2; ADC b+2; STA c+2; RTL.
ADD4_BYTES = "18" "AD1400" "6D1800" "8D1C00" "AD1600" "6D1A00" "8D1E00" "6B" + "00" * 12

CASES = [
    ("a dotted name from a library (MCOPY); a nested call too",
     "main     start\n         mcopy d.mac\n" + CALLS, CALLS_BYTES),
    ("a dotted name from a COPY'd macro file",
     "main     start\n         copy d.mac\n" + CALLS, CALLS_BYTES),
    ("ADD4 adds the high word through ~LDA.H / ~OP.H / ~STA.H (as Asm.mac does)",
     "main     start\n         mcopy d.mac\n" + ADD4, ADD4_BYTES),
    ("NAME.&param is still a suffix parameter (ledger ASM-28)",
     "main     start\n         mcopy d.mac\n         op.lda foo\nfoo      ds 2\n         end\n", "AD03000000"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    fails = []
    for name, src, want in CASES:
        with tempfile.TemporaryDirectory(prefix="asm203_") as td:
            for f, text in (("m.asm", src), ("d.mac", MAC)):
                with open(os.path.join(td, f), "w", newline="\n") as fh:
                    fh.write(text)
            s = os.path.join(td, "m.asm")
            out = s + ".bin"
            r = subprocess.run([asm, "--format", "bin", s, "-o", out], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            o = r.stdout + r.stderr
            got = open(out, "rb").read().hex().upper() if os.path.isfile(out) else None
            bad = []
            if got != want:
                bad.append("bytes %s, want %s" % (got, want))
            if r.returncode != 0:
                bad.append("rc %d, want 0" % r.returncode)
            if "warning" in o.lower():
                bad.append("unexpected warning")
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), o.strip()[-400:]))
            else:
                print("  PASS  " + name)
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: dotted macro names follow ORCA/M p. 335 (bytes checked)")
    return 0


if __name__ == "__main__":
    sys.exit(main())