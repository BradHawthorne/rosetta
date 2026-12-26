#!/usr/bin/env python3
"""A macro `IF` whose AND / OR connective is set off by a TAB (or several blanks) is still a connective.

First-principles unit A1 (gsos61 blocker register; motivating file GSToolbox/Animation/IOLib.Aii).

Apple's `all.game.macros` writes its pushword guard as

    IF  &addr[1:1]='#'<TAB>AND &SETTING('LONGA')='ON' THEN
    pea |&addr[2:255]
    ELSE ... lda &addr / pha

The macro-condition splitter only recognised a connective with a SPACE before it, so the TAB-separated form was never split.
The whole text was read as one comparison, which came out true, so `pushword PalletNum` took the PEA branch with the first
letter of the operand cut off (`pea |alletNum`, an unresolved external) instead of `lda PalletNum / pha`.  The bytes were
wrong, not just a warning.  MPW separates tokens by any blank or tab.

usage: ASMIIGS_BIN=... test_macro_if_tab_connective.py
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
\tlongi on
\tmacro
\tpw &addr
\tif &addr[1:1]='#'%(sep)sand%(sep2)s&setting('longa')='ON' then
\tpea |&addr[2:255]
\telse
\tlda &addr
\tpha
\tendif
\tmend
\tmacro
\tor1 &addr
\tif &addr[1:1]='#'%(sep)sor%(sep2)s&addr[1:1]='$' then
\tnop
\telse
\tasl a
\tendif
\tmend
foo\tequ $1234
p\tproc
\tpw foo
\tpw #5
\tor1 #1
\tor1 foo
\trts
\tendp
\tend
"""
# lda $1234 ; pha ; pea 5 ; nop (the `#` arm of the OR) ; asl a (neither arm) ; rts
WANT = bytes([0xAD, 0x34, 0x12, 0x48, 0xF4, 0x05, 0x00, 0xEA, 0x0A, 0x60])


def build(td, name, text):
    p = os.path.join(td, name + ".aii")
    with open(p, "w", newline="\n", encoding="ascii") as f:
        f.write(text)
    out = os.path.join(td, name + ".omf")
    r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
    code = segment_code(out) if r.returncode == 0 and os.path.exists(out) else None
    return r, ({n: bytes(d) for n, d in code} if code else None)


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    bad = 0
    with tempfile.TemporaryDirectory(prefix="ifconn_") as td:
        for label, sep, sep2 in (("spaces (control)", " ", " "), ("TAB before the connective", "\t", " "),
                                 ("TAB on both sides", "\t", "\t"), ("several blanks", "  ", "  ")):
            r, code = build(td, "t", SRC % dict(sep=sep, sep2=sep2))
            ok = r.returncode == 0 and code is not None and code.get("p") == WANT
            msg = "" if ok else "\n  rc=%d code=%r\n%s" % (r.returncode, code, (r.stdout + r.stderr)[:400])
            print("%s connective set off by %s%s" % ("PASS" if ok else "FAIL", label, msg))
            bad += not ok
            if ok and "Unresolved" in (r.stdout + r.stderr):
                print("FAIL unresolved-expression warning on %s" % label)
                bad += 1
    print("\n%s: asmiigs_macro_if_tab_connective" % ("FAIL (%d)" % bad if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())