#!/usr/bin/env python3
"""ORCA/M labels that start with `~` and a digit.  Ledger ASM-207.

ORCA/M 2.0 Assembler Reference: a label starts with a letter, `~` or `_` and
continues with letters, digits, `~` or `_`; the assembler's expression syntax
(pp. 311-312) has no `~` operator (the `~expr` of p. 222 is the shell's).
ORCA's own macros (ADD4/SUB4 in Asm.mac and File.mac) branch around one
instruction to `~&SYSCNT`, i.e. `BCC ~1`.  asmiigs read `~1` as NOT 1 and
assembled `90 F2` (target $FFFE), rc 0.  Every case compares bytes.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

CASES = [
    ("macro: BCC ~&SYSCNT branches over one instruction",
     "         macro\n&lab     skip\n         bcc ~&syscnt\n         nop\n~&syscnt anop\n         mend\n"
     "main     start\n         skip\n         skip\n         rtl\n         end\n",
     "9001EA" "9001EA" "6B"),
    ("open code: LDA ~2 addresses the label ~2",
     "main     start\n         lda ~2\n~2       dc i'7'\n         end\n",
     "AD0300" "0700"),
    ("open code: a label `~~9` (tilde, tilde, digit)",
     "main     start\n         lda ~~9\n         rtl\n~~9      dc i'5'\n         end\n",
     "AD0400" "6B" "0500"),
    ("guard: `~name` was already a label",
     "main     start\n         lda ~ab\n~ab      dc i'3'\n         end\n",
     "AD0300" "0300"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    asm = os.path.abspath(ap.parse_args().asmiigs)
    fails = []
    for name, src, want in CASES:
        with tempfile.TemporaryDirectory(prefix="asm207_") as td:
            path = os.path.join(td, "m.asm")
            with open(path, "w", newline="\n") as fh:
                fh.write(src)
            out = path + ".bin"
            r = subprocess.run([asm, "--format", "bin", path, "-o", out], capture_output=True,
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
    print("PASS: ORCA/M ~digit labels are labels, not NOT (bytes checked)")
    return 0


if __name__ == "__main__":
    sys.exit(main())