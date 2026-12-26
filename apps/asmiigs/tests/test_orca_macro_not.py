#!/usr/bin/env python3
"""ORCA/M unary .NOT. in macro SETA/SETB/AIF.  Ledger ASM-209.

ORCA/M 2.0 Assembler Reference p. 313: "A factor is ... a factor preceded by
.NOT..  .NOT. is the boolean negation, producing true (1) if the following
factor is false, and false (0) if it is true" (2.1.0 FEval.asm EV5).  The
macro preprocessor had no `.NOT.`: `&n SETA .NOT.0` gave 0, and `AIF .NOT.&M,.B`
was taken as text, hence true, so ORCA's LONG macro skipped `LONGA ON` and
`AND #$8000` assembled 29 00, rc 0.  Every case compares bytes.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

LONG = (
    "         macro\n"
    "&lab     long &a,&b\n"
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
    "&lab     rep #&m*32+&i*16\n"
    "         aif .not.&m,.b\n"
    "         longa on\n"
    ".b\n"
    "         aif .not.&i,.c\n"
    "         longi on\n"
    ".c\n"
    "         mend\n"
)
HEAD = "main     start\n         longa off\n         longi off\n"


def body(lines: str) -> str:
    return ("         macro\n&lab     t\n         lclb &m\n         lcla &n\n&m       setb 1\n"
            + lines + "         mend\n" + HEAD + "         t\n         end\n")


CASES = [
    ("LONG M then AND #$8000 is a 16-bit immediate",
     LONG + HEAD + "         long M\n         and #$8000\n         end\n", "C220" "290080"),
    ("LONG I,M then LDX #$0902 is a 16-bit immediate",
     LONG + HEAD + "         long I,M\n         ldx #$0902\n         end\n", "C230" "A20209"),
    ("LONG M leaves LONGI off: LDX #2 stays 8-bit",
     LONG + HEAD + "         long M\n         ldx #2\n         end\n", "C220" "A202"),
    ("SETA .NOT.0 is 1", body("&n       seta .not.0\n         dc i1'&n'\n"), "01"),
    ("SETA .NOT.1 is 0", body("&n       seta .not.1\n         dc i1'&n'\n"), "00"),
    ("AIF (.NOT.&m) with &m=1 does not branch",
     body("         aif (.not.&m),.b\n         dc i1'9'\n.b\n         dc i1'1'\n"), "0901"),
    ("AIF .NOT.0 branches",
     body("         aif .not.0,.b\n         dc i1'9'\n.b\n         dc i1'1'\n"), "01"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    asm = os.path.abspath(ap.parse_args().asmiigs)
    fails = []
    for name, src, want in CASES:
        with tempfile.TemporaryDirectory(prefix="asm209_") as td:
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
    print("PASS: ORCA/M .NOT. in macro SETA/SETB/AIF (bytes checked)")
    return 0


if __name__ == "__main__":
    sys.exit(main())