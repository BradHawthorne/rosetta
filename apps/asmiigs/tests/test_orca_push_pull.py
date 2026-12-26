#!/usr/bin/env python3
"""ORCA's ph2/ph4/pl2/pl4 built-ins assemble as the instructions they stand for.  Ledger ASM-90.

asmiigs accepts ORCA/M's push and pull shorthands as built-ins:

        ph2  #val      pea val
        ph2  addr      lda addr / pha
        ph4  #val      pea ^val / pea val
        ph4  addr      lda addr+2 / pha / lda addr / pha
        pl2  addr      pla / sta addr
        pl4  addr      pla / sta addr / pla / sta addr+2

Like the SEP/REP pseudos (ASM-89), their only emitting bodies were in the
uncompiled dir_disabled.c: the live handler advanced the location counter by
three to eight bytes and emitted nothing.  They are now expanded into those
lines and assembled through the same path as a macro expansion, so a
relocatable operand keeps its relocation and a direct-page operand gets the
direct-page form.

The assertion is the strongest available: each built-in's object equals the
object of the same source with the expansion written out by hand -- the code
bytes and the relocation records.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

HEAD = "\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\nCode\t\tPROC\tEXPORT\n"
TAIL = "\t\trts\nVar\t\tDC.L\t0\nZp\t\tEQU\t$10\n\t\tENDP\n\t\tEND\n"

# (built-in line, hand-written expansion)
CASES = [
    ("ph2\t#$1234", ["pea\t$1234"]),
    ("ph2\t#Var", ["pea\tVar"]),
    ("ph2\tVar", ["lda\tVar", "pha"]),
    ("ph2\tZp", ["lda\tZp", "pha"]),
    ("ph2\tVar,x", ["lda\tVar,x", "pha"]),
    ("ph4\t#$12345678", ["pea\t$1234", "pea\t$5678"]),
    ("ph4\t#Var", ["pea\tVar>>16", "pea\tVar"]),
    ("ph4\tVar,x", ["lda\tVar+2,x", "pha", "lda\tVar,x", "pha"]),
    ("ph4\tVar", ["lda\tVar+2", "pha", "lda\tVar", "pha"]),
    ("ph4\tZp", ["lda\tZp+2", "pha", "lda\tZp", "pha"]),
    ("pl2\tVar", ["pla", "sta\tVar"]),
    ("pl2\tZp", ["pla", "sta\tZp"]),
    ("pl4\tVar", ["pla", "sta\tVar", "pla", "sta\tVar+2"]),
    ("pl4\tZp", ["pla", "sta\tZp", "pla", "sta\tZp+2"]),
]


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120, errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"))
    import omf_sites  # noqa: E402
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="asm90_") as td:
        def build(tag, body):
            s, o = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".omf")
            with open(s, "w", newline="\n") as fh:
                fh.write(HEAD + "".join("\t\t%s\n" % x for x in body) + TAIL)
            r = run([a.asmiigs, s, "-o", o])
            return r, o
        for builtin, expansion in CASES:
            name = builtin.replace("\t", " ")
            r1, o1 = build("b", [builtin])
            r2, o2 = build("h", expansion)
            if r2.returncode:
                fails.append("%s: hand expansion did not assemble: %s" % (name, (r2.stdout + r2.stderr)[-200:]))
                continue
            if r1.returncode:
                fails.append("%s: did not assemble: %s" % (name, (r1.stdout + r1.stderr).strip()[-200:]))
                continue
            c1 = [x[1] for x in segment_code(o1) or []]
            c2 = [x[1] for x in segment_code(o2) or []]
            if c1 != c2:
                fails.append("%s: bytes %s, hand expansion %s" %
                             (name, b"".join(c1).hex(" "), b"".join(c2).hex(" ")))
            s1 = omf_sites.reloc_sites(a.dumpiigs, o1)
            s2 = omf_sites.reloc_sites(a.dumpiigs, o2)
            if s1 != s2:
                fails.append("%s: records %r, hand expansion %r" % (name, sorted(s1.items()), sorted(s2.items())))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: %d ph2/ph4/pl2/pl4 forms equal their hand-written expansions" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
