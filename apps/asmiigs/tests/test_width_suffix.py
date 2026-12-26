#!/usr/bin/env python3
"""Instruction width suffixes `.B` and `.A` are consumed, not glued to the operand.

Ledger Appendix B ASM-29: the parser documents `.B` and `.A` on instructions as
"ignore (default/DP addressing)" but never advanced past them, so `LDA.B $12`
handed the operand evaluator the text `.B $12`.  That became an unresolved
external, assembled as `LDA abs` with a zero address (`AD 00 00`) and only a
warning: wrong bytes behind a success code.

Asserted: `.B` and `.A` are stripped and default addressing selection applies
(direct page for `$12`, absolute for `$1234`) with no external reference, while
`.W` (force absolute) and `.L` (force long) keep their existing meaning.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")

CASES = [
    ("LDA.B $12",   bytes([0xA5, 0x12])),
    ("LDA.A $1234", bytes([0xAD, 0x34, 0x12])),
    ("STA.B $40",   bytes([0x85, 0x40])),
    ("lda.a $2345", bytes([0xAD, 0x45, 0x23])),
    ("LDA.W $12",   bytes([0xAD, 0x12, 0x00])),        # control: .W forces absolute
    ("LDA.L $12",   bytes([0xAF, 0x12, 0x00, 0x00])),  # control: .L forces long
]


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []
    with tempfile.TemporaryDirectory() as d:
        for text, want in CASES:
            src = os.path.join(d, "s.s")
            out = os.path.join(d, "s.bin")
            if os.path.exists(out):
                os.remove(out)
            with open(src, "w", newline="\n") as f:
                f.write(f"         MACHINE 65816\n         ORG $2000\n         {text}\n")
            r = subprocess.run([ASM, "--format", "bin", "-o", out, src],
                               capture_output=True, text=True)
            msg = r.stderr + r.stdout
            got = open(out, "rb").read() if os.path.exists(out) else None
            ok = (r.returncode == 0 and got == want and
                  "extern" not in msg.lower() and "unresolved" not in msg.lower())
            print(f"{'PASS' if ok else 'FAIL'}: {text:12} -> "
                  f"{got.hex(' ') if got else '-'} (want {want.hex(' ')})"
                  + ("" if ok else f"  [{msg.strip()[:120]}]"))
            if not ok:
                failures.append(text)
    if failures:
        print(f"FAILED: {failures}")
        return 1
    print("ALL PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
