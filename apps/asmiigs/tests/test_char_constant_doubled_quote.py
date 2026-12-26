#!/usr/bin/env python3
"""A doubled quote inside a character constant is an apostrophe: `''''` is the character `'`.

First-principles unit A5 (gsos61 blocker register; GSFirmware/Monitor/DISASM.MINIASM.aii `cmp #''''` ; the root's only error).

    CMP #''''    ; quote terminates miniassembler ASCII input'

The character-constant scanner ended the literal at the first closing quote it met, so `''''` was an empty literal followed by
two stray quotes ("cannot parse operand expression" through a generic "Invalid instruction").  MPW writes the quote character
as `''''` (and a quote inside a string by doubling it). 

usage: ASMIIGS_BIN=... test_char_constant_doubled_quote.py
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
\tlonga off
\tlongi off
p\tproc
\tcmp #''''\t; quote terminates miniassembler ASCII input'
\tcmp #'''' ; plain blank
\tlda #'a'
\tldx #''''+1
\trts
\tendp
\tend
"""
WANT = bytes([0xC9, 0x27, 0xC9, 0x27, 0xA9, 0x61, 0xA2, 0x28, 0x60])


def build(td, name, text):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + ".omf")
    r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
    code = {n: bytes(d) for n, d in segment_code(out)} if r.returncode == 0 and os.path.exists(out) else None
    return r, code


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0
    with tempfile.TemporaryDirectory(prefix="dq_") as td:
        r, code = build(td, "dq", SRC)
        ok = code is not None and code.get("p") == WANT
        print("%s `''''` is the apostrophe character%s" % ("PASS" if ok else "FAIL", "" if ok else "\n  rc=%d code=%r\n%s" % (r.returncode, code, (r.stdout + r.stderr)[:300])))
        bad += not ok
    print("\n%s: asmiigs_char_constant_doubled_quote" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())