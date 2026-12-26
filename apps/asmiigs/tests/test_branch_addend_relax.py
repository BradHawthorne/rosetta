#!/usr/bin/env python3
"""A forward branch to `label+N` / `label-N` tightens like one to `label`.
Ledger ASM-95.

Pass 1 reserves the 5-byte `b<cc> *+5 / brl` form for a forward branch whose
target is not yet defined, and the relaxer later shrinks the sites whose
target lands in range.  It looked the target up by the operand's whole text,
so `x+1` (no symbol of that name) never resolved and every forward branch to
`label+N` stayed long: `bne x+1` two bytes before `x` came out as
`f0 03 82 01 00`.  The relaxer now splits `name +/- constant` and resolves
the name.

Checks (each in a PROC, and in the default segment):
  - `bne x+1`, `bne x-1`, `bne x+$2`, `bra x+1`, `bcc @l+1` assemble short and
    hit the right byte;
  - a forward `bne x+1` whose target is 130 bytes away still expands
    (`f0 03 82 ...`) to the right byte;
  - `bne x` and `bne *+3` are unchanged.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

HEAD = "\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\nP\t\tPROC\n"
TAIL = "\t\trtl\n\t\tENDP\n\t\tEND\n"

# (operand, mnemonic, body after the branch, expected code bytes)
CASES = [
    ("x+1", "bne", "x\t\tnop\n\t\tnop\n", "d001eaea6b"),
    ("x-1", "bne", "\t\tnop\nx\t\tnop\n", "d000ea" "ea6b"),
    ("x+$2", "bne", "x\t\tnop\n\t\tnop\n\t\tnop\n", "d002eaeaea6b"),
    ("x+1", "bra", "x\t\tnop\n\t\tnop\n", "8001eaea6b"),
    ("x", "bne", "x\t\tnop\n\t\tnop\n", "d000eaea6b"),
    ("*+3", "bne", "\t\tnop\n\t\tnop\n", "d001eaea6b"),
]


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="asm95_") as td:
        def code_of(src, tag):
            s = os.path.join(td, tag + ".s")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            o = os.path.join(td, tag + ".omf")
            r = run([a.asmiigs, s, "-o", o])
            if r.returncode or not os.path.exists(o):
                fails.append("%s: did not assemble: %s" % (tag, (r.stderr or r.stdout)[-300:]))
                return None
            return b"".join(c for _, c in (segment_code(o) or [])).hex()

        for n, (opnd, mn, body, want) in enumerate(CASES):
            src = HEAD + "\t\t%s\t%s\n" % (mn, opnd) + body + TAIL
            got = code_of(src, "c%d" % n)
            if got is not None and got != want:
                fails.append("%s %s: %s, want %s" % (mn, opnd, got, want))

        # ORCA @-local target with an addend.
        src = (HEAD + "@a\t\tnop\n\t\tbcc\t@l+1\n@l\t\tnop\n\t\tnop\n" + TAIL)
        got = code_of(src, "atl")
        if got is not None and got != "ea9001eaea6b":
            fails.append("bcc @l+1: %s, want ea9001eaea6b" % got)

        # Out of range: still expands, and to the right byte.
        src = HEAD + "\t\tbne\tx+1\n" + "\t\tnop\n" * 130 + "x\t\tnop\n\t\tnop\n" + TAIL
        got = code_of(src, "far")
        if got is not None:
            # site 0: beq +3 / brl; brl ends at 5; x at 5+130=135; target 136.
            want = "f00382" + (136 - 5).to_bytes(2, "little").hex()
            if not got.startswith(want):
                fails.append("far bne x+1: %s..., want %s..." % (got[:10], want))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: forward branches to label+/-N tighten like branches to label")
    return 0


if __name__ == "__main__":
    sys.exit(main())
