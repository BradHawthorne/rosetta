#!/usr/bin/env python3
"""A symbol on a segment's undecodable tail must still be defined.  DSM-41.

When the bytes left in a segment cannot form a whole instruction, the emitter
falls back to raw `DB` -- deliberately, so the tail degrades to data rather
than to the next segment's contents (ledger DSM-29).  That path printed twelve
spaces where the label column belongs, so a symbol sitting on those bytes was
referenced elsewhere and defined nowhere, and deasmiigs refused its own output.

Two of the three modules it still refused were exactly this:

  * `MediaCtlTool/MediaCtrlMgr.asm` -- `StartedFlag` at $0001AC, two bytes from
    the end of its `MCStartup` segment, where an `$FF` (`SBC long,X`) needs four
    bytes and cannot fit.
  * `QD/rgndefs.asm` -- `loc_000F90` on the segment's final byte.

The fixture is that shape in twelve lines.  `SEGA` ends with `$FF,$FF`: reached
as code by the linear walk, `$FF` wants four bytes and two remain, so the
fallback fires with `tailsym` sitting on the first of them.

The assertion that discriminates is the DEFINITION, not the round trip: the
reference from `SEGB` is emitted as a literal, so a missing definition does not
by itself change any byte here.  It changes them in the corpus, where the
reference does use the name -- and there it made deasmiigs reject the whole
decompile.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "..", "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         EXPORT tailsym
         NOP
         NOP
tailsym  DB    $FF,$FF
         ENDP
SEGB     PROC
         LDA   |tailsym
         RTL
         ENDP
"""

# `tailsym` alone on a line, or in the label column of one.
DEF_RE = re.compile(r"^tailsym\b", re.M)


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "tail.s")
        omf = os.path.join(td, "tail.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1

        # The fixture is only meaningful if the object really carries a symbol
        # on the tail; if asmiigs stops emitting it, the test must say so rather
        # than pass vacuously.
        segs = segment_code(omf)
        if not segs or len(segs) < 2:
            print("FAIL: fixture object has no second segment")
            return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused the fixture\n" + r.stdout + r.stderr)
            return 1

        text = open(out, encoding="utf-8", errors="replace").read()
        if not DEF_RE.search(text):
            print("FAIL: `tailsym` sits on the segment's undecodable tail and "
                  "the emitted source never defines it (DSM-41).  A reference "
                  "to it elsewhere would name a symbol the assembler resolves "
                  "to zero.")
            for line in text.splitlines():
                if "DB      $FF" in line or "tailsym" in line:
                    print("    " + line)
            return 1

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted source did not reassemble\n" + r.stdout + r.stderr)
            return 1
        a, b = segment_code(omf), segment_code(rt)
        if not a or not b:
            print("FAIL: object unreadable")
            return 1
        ca = b"".join(d for _, d in a)
        cb = b"".join(d for _, d in b)
        if ca != cb:
            print("FAIL: code bytes differ after the round trip")
            print("  original    %s" % ca.hex())
            print("  reassembled %s" % cb.hex())
            return 1

    print("PASS: a symbol on an undecodable segment tail is defined, and the "
          "round trip is exact")
    return 0


if __name__ == "__main__":
    sys.exit(main())
