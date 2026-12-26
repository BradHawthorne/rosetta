#!/usr/bin/env python3
"""ORCA/M SETB evaluates the substituted operand, as SETA does.  Ledger ASM-208.

2.1.0 FSntx.asm SETA1 and SETB1 both find the operand (OPRF) and evaluate it
(FEVAL) on the line after symbolic-parameter substitution.  asmiigs evaluated
a SETB operand unsubstituted, so `"&A"="M"` compared the text `&A`: ORCA's
LONG/SHORT macros (`&M SETB "&A"="M"`, `REP #&M*32+&I*16`) assembled REP #0 /
SEP #0, rc 0.  A quoted string is a number in FEval (STREV packs up to four\ncharacters), so the comparison is case-sensitive; the calls use upper case as\nORCA's own sources do.  Every case compares bytes.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SHORT = (
    "         macro\n"
    "&lab     short &a,&b\n"
    "         lclb &i\n"
    "         lclb &m\n"
    "&a       amid &a,1,1\n"
    "&m       setb \"&a\"=\"M\"\n"
    "&i       setb \"&a\"=\"I\"\n"
    "         aif c:&b=0,.a\n"
    "&b       amid &b,1,1\n"
    "&m       setb (\"&b\"=\"M\").or.&m\n"
    "&i       setb (\"&b\"=\"I\").or.&i\n"
    ".a\n"
    "&lab     sep #&m*32+&i*16\n"
    "         mend\n"
)
CASES = [
    ("SHORT M -> SEP #$20", SHORT + "main     start\n         short M\n         end\n", "E220"),
    ("SHORT I,M -> SEP #$30", SHORT + "main     start\n         short I,M\n         end\n", "E230"),
    ("SHORT I -> SEP #$10", SHORT + "main     start\n         short I\n         end\n", "E210"),
    ("SETB with a quoted parameter, false arm",
     "         macro\n&lab     t &a\n         lclb &m\n&m       setb \"&a\"=\"Q\"\n         dc i1'&m'\n"
     "         mend\nmain     start\n         t M\n         end\n", "00"),
    ("SETB of a plain comparison (guard)",
     "         macro\n&lab     t\n         lclb &m\n&m       setb 2=2\n         dc i1'&m'\n"
     "         mend\nmain     start\n         t\n         end\n", "01"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    asm = os.path.abspath(ap.parse_args().asmiigs)
    fails = []
    for name, src, want in CASES:
        with tempfile.TemporaryDirectory(prefix="asm208_") as td:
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
    print("PASS: ORCA/M SETB substitutes before evaluating (bytes checked)")
    return 0


if __name__ == "__main__":
    sys.exit(main())