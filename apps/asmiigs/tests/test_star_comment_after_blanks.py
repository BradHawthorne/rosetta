#!/usr/bin/env python3
"""A `*` comment after a long blank run ends the operand (NoteSynth/NoteOn.aii); `a * b` with one blank is still a product.

First-principles unit A3 (gsos61 blocker register).

    lda   inst_ptr                 * A wave is easy, its a fixed

The operand scanner took `inst_ptr  ...  * A wave is easy, its a fixed` as one expression, so the operand was an unresolved external
(`lda abs` + a warning) instead of the direct-page `lda inst_ptr`.  Measured over the 753 asm sources: every line that has a
blank run before a ` * ` is either a product written with ONE blank (`equ $100 * 16`, `#READ_TIME_HEX * $100 + MISC_TSN`: 8 lines)
or a trailing comment after at least 3 blanks (16 lines, all NoteSynth).  The rule is the existing multi-blank comment rule
(4+ spaces then a word) extended to a `*` that is followed by a blank.

usage: ASMIIGS_BIN=... test_star_comment_after_blanks.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

SRC = """\
\tmachine m65816
\tlonga on
inst_ptr\tequ 5
p\tproc
\tlda inst_ptr                 * A wave is easy, its a fixed
\tlda inst_ptr     * five blanks
\tlda #3 * 4
\tlda #$100 * 2
\tlda #2 * 3 * 4
\trts
\tendp
\tend
"""
# dp lda twice; then immediates 12, $200, 24 (products with single blanks stay products)
WANT = bytes([0xA5, 0x05, 0xA5, 0x05, 0xA9, 0x0C, 0x00, 0xA9, 0x00, 0x02, 0xA9, 0x18, 0x00, 0x60])


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="starc_") as td:
        p = os.path.join(td, "s.aii")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "s.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = {n: bytes(d) for n, d in segment_code(out)} if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and code.get("p") == WANT and "Unresolved" not in (r.stdout + r.stderr)
        print("%s a blank run then `* text` is a comment; `a * b` stays a product%s" % (
            "PASS" if ok else "FAIL", "" if ok else "\n  rc=%d code=%r\n%s" % (r.returncode, code, (r.stdout + r.stderr)[:400])))
    print("\n%s: asmiigs_star_comment_after_blanks" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())