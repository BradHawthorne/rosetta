#!/usr/bin/env python3
"""A macro sequence label's own line is assembled, whether a GOTO lands on it or not.  Ledger ASM-111.

GSToolbox/Sys.Resources/New.Stack.Macros, ExitCode:

            IF  qLSize > 2      GOTO .LARGEFRAME
    ...
    .LARGEFRAME ldx <1+qLSize
            tdc

The expander skipped every line that opens with a `.label`, and a taken GOTO/AGO/AIF resumed on the
line AFTER its target.  So `ldx <1+qLSize` was never assembled, and FrameControl.Load (Sys.Resources
rCtlDefProc $07FF0003) was 2 bytes shorter than Apple's: `ldx $05` missing from its epilogue.  In MPW
a sequence symbol labels its line, and the operation on that line is assembled.

Checks, on a macro whose label lines carry instructions:
  - a taken `IF 1 GOTO .T` lands on `.T lda #$1234` and assembles it, skipping the `nop`;
  - falling through to `.F lda #$5678` assembles it too;
  - `AGO .A` landing on `.A ldx #$9ABC` assembles it;
  - a label line holding only a comment emits nothing.

usage: ASMIIGS_BIN=... test_macro_goto_label_op.py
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
\t\tMACHINE\tM65816
\t\tMACRO
&lab\t\tJumpy
\t\tIF 1 GOTO .T
\t\tnop
.T\t\tlda\t#$1234
.F\t\tlda\t#$5678
\t\tAGO\t.A
\t\tnop
.A\t\tldx\t#$9ABC
.C\t\t; only a comment
\t\trtl
\t\tMEND
P\t\tPROC
\t\tlonga on
\t\tlongi on
\t\tJumpy
\t\tENDP
\t\tEND
"""
WANT = bytes.fromhex("a93412" "a97856" "a2bc9a" "6b")


def main():
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory(prefix="mgoto_") as td:
        p = os.path.join(td, "g.aii")
        with open(p, "w", newline="\n", encoding="ascii") as f:
            f.write(SRC)
        out = os.path.join(td, "g.omf")
        r = subprocess.run([ASM, p, "-o", out], capture_output=True, text=True, timeout=120)
        code = dict(segment_code(out)).get("P") if r.returncode == 0 and os.path.exists(out) else None
        ok = code is not None and bytes(code) == WANT
        print("%s macro label lines are assembled (GOTO, fall-through, AGO)%s" % (
            "PASS" if ok else "FAIL", "" if ok else "\n  got  %s\n  want %s\n%s" % (
                bytes(code).hex() if code is not None else None, WANT.hex(), (r.stdout + r.stderr)[-400:])))
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
