#!/usr/bin/env python3
"""An EQU of several relocatable terms keeps how many bases they net to.

Ledger ASM-74, the follow-up ASM-73 left open.  ASM-73 counts the
relocatable bases of an operand to decide whether it is a constant (they
cancel) or an address (one is left).  An EQU name counted as one base,
whatever its operand held, so:
  - `K equ A3-A1-A2` then `dc.w K+A1` (the constant A3-A2) counted two
    bases and was refused;
  - `L equ A1+A2` then `dc.w L` (two bases, which no relocation record
    can carry) counted one and assembled with one base-adding cRELOC;
  - `dc.w L-A1` (the address A2) counted none and lost its relocation.
The name now carries its operand's net count, and a use weighs it by that.
Fields are read back in the simulator at two load addresses: a constant
reads the same at both, an address moves with the load.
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
A1       dc.w  0
A2       dc.w  0
A3       dc.w  0
K        equ   A3-A1-A2
L        equ   A1+A2
F1       dc.w  K+A1
F2       dc.w  A1+K
F3       dc.w  L-A1
F4       dc.w  A1+A2-L
F5       dc.w  K+A1+A2
         ENDP
         END
"""
# stp at 0, A1..A3 at 1,3,5, F1..F5 at 7..15.  (name, offset, value, relocated)
WANT = [("K+A1", 7, 5 - 3, False),
        ("A1+K", 9, 5 - 3, False),
        ("L-A1", 11, 3, True),
        ("A1+A2-L", 13, 0, False),
        ("K+A1+A2", 15, 5, True)]

# Uses whose bases net to neither 0 nor 1: refused, naming the operand.
REFUSED = ["K", "L", "L+A1"]
REFUSE_SRC = """         MACHINE M65816
P        PROC
         dc.w  %s
A1       dc.w  0
A2       dc.w  0
A3       dc.w  0
K        equ   A3-A1-A2
L        equ   A1+A2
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
    with tempfile.TemporaryDirectory(prefix="rosetta-asm74-") as td:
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
                    ["%X:16=0" % (load + off) for _n, off, _v, _r in WANT])
            got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                             r.stdout + r.stderr)
            if len(got) != len(WANT):
                fails.append("sim_runner gave %d reads at $%05X\n%s" %
                             (len(got), load, r.stdout + r.stderr))
                continue
            for (name, _off, want, reloc), (_a, v) in zip(WANT, got):
                if reloc:
                    want += load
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
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: %d uses of multi-base EQUs read right at two load addresses; "
          "%d unbalanced uses refused" % (len(WANT), len(REFUSED)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
