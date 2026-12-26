#!/usr/bin/env python3
"""An operand holding an imported name after a constant is two bytes.  Ledger ASM-213.

ORCA/M Assembler Reference p. 309: "If any term in the expression is a label
that must be relocated, the expression itself must also be relocated ... In the
case of a relocatable expression, the assembler will always opt for the
two-byte form of the address, unless it is explicitly overridden."  ORCA's
MOVE4 / ADD4 macros write `STA 2+&T`.  With `stp` in another segment, asmiigs
read `STA 2+STP` as the constant 2 and assembled direct page `85 02` with no
record (one byte shorter than the pass that sized it), rc 0; `STA STP+2` was
already right.  Checked: the code bytes and the EXPR record (stp + 2).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

DATA = "dat      data\nstp      ds    4\n         end\n"
SEG_RE = re.compile(r'^  segment \d+ .*name="([^"]*)"')


def src(body: str, using: bool = False, macro: str = "") -> str:
    return (macro + DATA + "main     start\n" + ("         using dat\n" if using else "") +
            "         longa on\n" + body + "         rts\n         end\n")


MOVE4 = ("         macro\n&lab     move4 &f,&t\n&lab     lda   2+&f\n         sta   2+&t\n"
         "         lda   &f\n         sta   &t\n         mend\n")
# (name, source, code bytes, EXPR records [(label, value)] in segment main)
CASES = [
    ("STA 2+STP, DATA segment", src("         sta   2+stp\n"), "8D000060", [("stp", 2)]),
    ("STA 2+STP under USING", src("         sta   2+stp\n", using=True), "8D000060", [("stp", 2)]),
    ("MOVE4 $40,STP high word (STA 2+&T)",
     src("         move4 $40,stp\n", macro=MOVE4), "A5428D0000A5408D000060", [("stp", 2), ("stp", 0)]),
    ("STA STP+2 (already right)", src("         sta   stp+2\n"), "8D000060", [("stp", 2)]),
    ("STA 2+5 is a constant: direct page", src("         sta   2+5\n"), "850760", []),
]


def exprs(dumpiigs: str, omf: str):
    out, cur, lab = [], None, None
    for line in subprocess.run([dumpiigs, omf], capture_output=True, text=True,
                               errors="replace", timeout=60).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(1)
            continue
        if cur != "main":
            continue
        m = re.search(r"PushLabel.*label=(\S+)", line)
        if m:
            lab = m.group(1)
            continue
        m = re.search(r"Value.*value=\$([0-9A-Fa-f]+)", line)
        if m and lab is not None:
            out.append((lab, int(m.group(1), 16)))
            lab = None
        elif lab is not None and re.search(r"\. End\b", line):
            out.append((lab, 0))          # a bare label: no addend
            lab = None
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    fails = []
    for name, text, want_code, want_expr in CASES:
        with tempfile.TemporaryDirectory(prefix="asm213_") as td:
            path = os.path.join(td, "m.asm")
            omf = os.path.join(td, "m.omf")
            with open(path, "w", newline="\n") as fh:
                fh.write(text)
            r = subprocess.run([a.asmiigs, path, "-o", omf], capture_output=True, text=True,
                               errors="replace", timeout=120, cwd=td)
            bad = []
            if r.returncode != 0 or not os.path.isfile(omf):
                bad.append("rc %d" % r.returncode)
            else:
                segs = dict((n, d) for n, d in (segment_code(omf) or []))
                got = segs.get("main", b"").hex().upper()
                if got != want_code:
                    bad.append("code %s, want %s" % (got, want_code))
                got_e = exprs(a.dumpiigs, omf)
                if got_e != want_expr:
                    bad.append("EXPR %s, want %s" % (got_e, want_expr))
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad), (r.stdout + r.stderr).strip()[-300:]))
            else:
                print("  PASS  " + name)
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: imported operand after a constant is two bytes with its EXPR")
    return 0


if __name__ == "__main__":
    sys.exit(main())