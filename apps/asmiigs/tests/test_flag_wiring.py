#!/usr/bin/env python3
"""Advertised asmiigs flags either change behaviour or refuse.  Queue ASM-FLAG-WIRING.

The central flag registry accepted `--express-relocs`, `--express-byte-exact`,
`--honor-org`, `--assume-tracking` and `--asm-branch-narrow` on the asmiigs
command line, exited 0 and wrote byte-identical output: nothing in asmiigs read
those registry bits.  ASM-FLAG-WIRING refused them by name; ledger ASM-190
removed the registry rows (and `--scope2`, which changed no output), so they
are now unknown options.

The contract asserted here:

1. each of those flags (and `--scope2`) is refused: non-zero exit and no
   output file;
2. `--eval-expr` is refused too: evaluating OMF EXPR/LEXPR records is
   always on, and ledger LNK-67 removed the option with `ROSETTA_EVAL_EXPR`;
3. a wired registry flag (`--strict-emit`) is still accepted, so the refusal
   cannot be satisfied by rejecting every registry flag.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """         MACHINE 65816
Main     START
         LDA #$1234
         RTL
         END
"""

REFUSED = ("express-relocs", "express-byte-exact", "honor-org",
           "assume-tracking", "asm-branch-narrow", "scope2",
           "eval-expr")     # ledger LNK-67


def run(args, out):
    if os.path.exists(out):
        os.remove(out)
    return subprocess.run([ASM, *args, "-o", out, SRC_PATH],
                          capture_output=True, text=True)


def main() -> int:
    global SRC_PATH
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77

    failures = []
    with tempfile.TemporaryDirectory() as d:
        SRC_PATH = os.path.join(d, "t.s")
        with open(SRC_PATH, "w", newline="\n") as f:
            f.write(SRC)
        base = os.path.join(d, "base.omf")
        r = run([], base)
        if r.returncode != 0 or not os.path.exists(base):
            print(f"FAIL: baseline assembly rc={r.returncode}\n{r.stderr}")
            return 1
        with open(base, "rb") as f:
            base_bytes = f.read()

        for flag in REFUSED:
            out = os.path.join(d, f"{flag}.omf")
            r = run([f"--{flag}"], out)
            ok = r.returncode != 0 and not os.path.exists(out)
            print(f"{'PASS' if ok else 'FAIL'}: --{flag} refused "
                  f"(rc={r.returncode}, output={'yes' if os.path.exists(out) else 'no'})")
            if not ok:
                failures.append(flag)

        out = os.path.join(d, "strict.omf")
        r = run(["--strict-emit"], out)
        ok = r.returncode == 0 and os.path.exists(out)
        print(f"{'PASS' if ok else 'FAIL'}: control --strict-emit still accepted (rc={r.returncode})")
        if not ok:
            failures.append("strict-emit")

    if failures:
        print(f"FAILED: {', '.join(failures)}")
        return 1
    print("ALL PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
