#!/usr/bin/env python3
"""ORCA/M period after a symbolic parameter.  Ledger ASM-211.

Assembler Reference p. 341: "The period itself does not appear in the final
line.  It can be used after any symbolic parameter, regardless of how that
parameter was defined."  2.1.0 Forml.asm EV1 eats one period after the name and
its subscript.  asmiigs kept it: Asm.mac DOP's `DC &CNT.C' '` became
`DC 5.C' '` (its pad bytes dropped), `C'&P.X'` stored `AB.X`.  Bytes compared.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SUMMARY = "ORCA/M &name. concatenation (bytes checked)"


def mac(body: str) -> str:
    return ("         macro\n&lab     t1 &p\n         lcla &n\n&n       seta 3\n" + body +
            "         mend\nmain     start\n         t1 AB\n         end\n")


CASES = [
    ("DC &n.C' ' (Asm.mac DOP padding)", mac("         dc &n.c' '\n"), "202020", 0),
    ("C'&p.x' concatenates", mac("         dc c'&p.x'\n"), "414278", 0),
    ("I1'&n.0' is 30", mac("         dc i1'&n.0'\n"), "1E", 0),
    ("&p.. keeps one period", mac("         dc c'&p..'\n"), "41422E", 0),
    ("a label x&p.y is xABy",
     mac("x&p.y    dc i1'1'\n         dc a1'xABy'\n"), "0100", 0),
    ("&SYSCNT. concatenates", mac("         dc i1'&syscnt.0'\n"), "0A", 0),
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