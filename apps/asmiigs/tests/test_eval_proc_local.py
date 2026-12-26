#!/usr/bin/env python3
"""A macro's `&Eval(symbol)` reads the symbol the current PROC sees.  Ledger ASM-119.

GSToolbox/Midi/Drivers/Apple.Midi (and Card6850.Midi) define the stack frame in each PROC:

    Init      PROC ... s_argsize equ s_argend-s_argstart     ; 10
    Shutdown  PROC ... s_argsize equ s_argend-s_argstart     ; 4
              PopArgs1 s_argsize       ; &popnum SETA &Eval(&num)

An operand in Shutdown reads 4.  The macro preprocessor's symbol callback tried the plain table
lookup first, found Init's s_argsize (10), and PopArgs1 dropped 10 bytes of arguments where
Apple's SYSTEM/DRIVERS/APPLE.MIDI drops 4 (`sta 6,s`); the driver came out 5 bytes long.
The callback now walks the operand's scope ladder first.

Checks:
  - PROC A `sz equ 10`, PROC B `sz equ 4`; in each, `Show sz` (DC.B &Eval(&num)) then `DC.B sz`:
    A -> 0A 0A, B -> 04 04;
  - a global equate read from a PROC through &Eval still resolves (G equ 7 -> 07).

usage: ASMIIGS_BIN=... test_eval_proc_local.py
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
\tMACHINE\tM65816
G\tequ\t7
\tMACRO
&lab\tShow\t&num
\tLCLA\t&n
&n\tSETA\t&Eval(&num)
\tDC.B\t&n
\tMEND
A\tPROC
sz\tequ\t10
\tShow\tsz
\tDC.B\tsz
\tENDP
B\tPROC
sz\tequ\t4
\tShow\tsz
\tDC.B\tsz
\tShow\tG
\tENDP
\tEND
"""
WANT = {"A": "0a0a", "B": "040407"}


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="evalloc_") as td:
        p = os.path.join(td, "e.asm")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "e.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        got = ({k: bytes(v).hex() for k, v in segment_code(out)}
               if r.returncode == 0 and os.path.exists(out) else {})
        fails = 0
        for seg, want in WANT.items():
            ok = got.get(seg) == want
            print("%s PROC %s: &Eval and the operand agree (%s)%s" % (
                "PASS" if ok else "FAIL", seg, want,
                "" if ok else "  got %s\n%s" % (got.get(seg), (r.stdout + r.stderr)[-300:])))
            fails += not ok
        return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
