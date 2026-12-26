#!/usr/bin/env python3
"""Relocatable terms that cancel make a constant, whatever their order.

Ledger ASM-73.  `expr_net_reloc_count` decides whether an operand's
relocatable bases cancel (a constant) or leave one (an address).  It flipped
its sign at every `-`, binary or unary, and reset it at every `+`, so after
`A3-A1` the next `-A2` counted as +A2: `A3-A1-A2+A4` netted two bases where
it has none, and `A2-+A1` netted two where it has none.  Both kept the
leading label's relocation, so the loader added the segment base to a
constant.

The fields are read back in the simulator at two load addresses: a constant
reads the same at both.

An operand whose bases net to neither 0 nor 1 (`A3-A1-A2`, `A1+A2`) has no
relocation record that can carry it; it used to assemble silently with a
cRELOC that added the base once.  It is now refused.  In a RECORD template
`*` is a field offset, not an address, so `ds.b 16-*` there (GS/OS
Loader.Equates `filler ds.b id_entry_size-*`) is not refused.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import tempfile

SRC = """         MACHINE M65816
P        PROC
         stp
F1       dc.w  A3-A1-A2+A4
F2       dc.w  A3-A1+A2-A4
F3       dc.w  A2-+A1
F4       dc.w  A4-A1-A3+A2
F5       dc.w  A2-A1-1
A1       dc.w  0
A2       dc.w  0
A3       dc.w  0
A4       dc.w  0
         ENDP
         END
"""
# stp at 0, F1..F5 at 1,3,5,7,9; A1..A4 at 11,13,15,17.
WANT = [("A3-A1-A2+A4", 1, 15 - 11 - 13 + 17),
        ("A3-A1+A2-A4", 3, 15 - 11 + 13 - 17),
        ("A2-+A1", 5, 13 - 11),
        ("A4-A1-A3+A2", 7, 17 - 11 - 15 + 13),
        ("A2-A1-1", 9, 13 - 11 - 1)]

# Operands no relocation record can carry: refused, naming the operand.
REFUSED = ["A3-A1-A2", "A1+A2"]
REFUSE_SRC = """         MACHINE M65816
P        PROC
         dc.w  %s
A1       dc.w  0
A2       dc.w  0
A3       dc.w  0
         ENDP
         END
"""
# `*` in a RECORD template is an offset: 16-* is a plain count.
TEMPLATE_SRC = """         MACHINE M65816
T        RECORD 0
F1       ds.w  1
F2       ds.b  16-*
         ENDR
P        PROC
         lda   #T.F2
         ENDP
         END
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory(prefix="rosetta-asm73-") as td:
        src = os.path.join(td, "s.s")
        with open(src, "w", newline="\n") as fh:
            fh.write(SRC)
        obj = os.path.join(td, "s.o")
        r = run([args.asmiigs, src, "-o", obj])
        if r.returncode != 0:
            print("FAIL: assembly\n" + r.stdout + r.stderr)
            return 1
        image = os.path.join(td, "s.lnk")
        r = run([args.linkiigs, obj, "-o", image])
        if r.returncode != 0:
            print("FAIL: link\n" + r.stdout + r.stderr)
            return 1
        for load in (0x2000, 0x13456):
            r = run([args.sim, image, "%X" % load] +
                    ["%X:16=0" % (load + off) for _n, off, _v in WANT])
            got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                             r.stdout + r.stderr)
            if len(got) != len(WANT):
                fails.append("sim_runner gave %d reads at $%05X\n%s" %
                             (len(got), load, r.stdout + r.stderr))
                continue
            for (name, _off, want), (_a, v) in zip(WANT, got):
                if int(v, 16) != want & 0xFFFF:
                    fails.append("dc.w %s at $%05X: got $%s, want $%04X"
                                 % (name, load, v, want & 0xFFFF))
        for i, operand in enumerate(REFUSED):
            src = os.path.join(td, "r%d.s" % i)
            with open(src, "w", newline="\n") as fh:
                fh.write(REFUSE_SRC % operand)
            r = run([args.asmiigs, src, "-o", os.path.join(td, "r%d.o" % i)])
            out = r.stdout + r.stderr
            if r.returncode == 0 or ("`%s`" % operand) not in out or \
                    "neither cancel nor leave one address" not in out:
                fails.append("dc.w %s was not refused by name (exit %d)\n%s"
                             % (operand, r.returncode, out))
        src = os.path.join(td, "t.s")
        with open(src, "w", newline="\n") as fh:
            fh.write(TEMPLATE_SRC)
        r = run([args.asmiigs, src, "-o", os.path.join(td, "t.o")])
        if r.returncode != 0:
            fails.append("RECORD template `ds.b 16-*` refused\n" + r.stdout + r.stderr)
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: %d constants of cancelling relocatable terms read the same at two load addresses; "
          "%d unbalanced operands refused; a template's `*` is an offset" % (len(WANT), len(REFUSED)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
