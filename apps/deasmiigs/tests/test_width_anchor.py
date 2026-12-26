#!/usr/bin/env python3
"""An instruction may not be decoded across a known label.  Ledger DSM-27.

A symbol's address is an instruction boundary: it came from the object's own
symbol table, so nothing can legitimately start before it and end after it.

The fixture is `adb.asm`'s defect in nine lines.  `LDX #$1D4C` under `LONGI ON`
is `A2 4C 1D`, three bytes, with an exported label on the next.  deasmiigs's
emitter walks linearly from the top of the segment and arrives carrying 8-bit
X -- as it must, because the width was set by callers outside this object -- so
before the fix it read two bytes, took the `1D` as an opcode, and emitted

    ldx  #$4C
    ora  $F0CA,X          <- spans the label's address
    DB   $FD

resynchronising afterwards at the SAME byte count, which is why no length check
and no whole-object comparison could see it.  It exited 0.

Two things are asserted, because the first without the second is what made an
earlier version of this fix emit better source that reassembled WORSE:

  DECODE   the three-byte form is emitted and the label is a real definition.
  DECLARE  the emitted source states the width it used, and restores it, so
           reassembly reproduces the original bytes exactly.

The byte comparison is the assertion that matters: it fails if the width is
decoded but not declared, if it is declared but not restored, and if the
boundary is wrong.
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
         LONGI ON
start    CLC
         LDX  #$1D4C
         EXPORT tgt
tgt      DEX
         BEQ  tgt
         RTL
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()

    failures: list[str] = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "t.s")
        omf = os.path.join(td, "t.omf")
        out = os.path.join(td, "t.out.s")
        rt = os.path.join(td, "t.rt.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)

        a = subprocess.run([args.asmiigs, s, "-o", omf], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if a.returncode != 0 or not os.path.exists(omf):
            print("FAIL: asmiigs could not build the fixture (rc=%d)\n%s"
                  % (a.returncode, a.stdout + a.stderr))
            return 1

        d = subprocess.run([args.deasmiigs, omf, "-o", out], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if d.returncode != 0 or not os.path.exists(out):
            print("FAIL: deasmiigs rc=%d\n%s" % (d.returncode, d.stderr[-600:]))
            return 1
        text = open(out, encoding="latin-1").read()

        check("the wide immediate is decoded, not split",
              re.search(r"ldx\s+#\$1D4C", text, re.I) is not None,
              "" if "1D4C" in text else "got: " +
              repr([l for l in text.splitlines() if "ldx" in l.lower()][:2]))

        check("the label is a definition, not just a reference",
              re.search(r"^tgt\s+dex", text, re.I | re.M) is not None,
              [l for l in text.splitlines() if l.lower().startswith("tgt")][:2])

        check("the width it used is stated in the source",
              re.search(r"LONGI\s+ON", text, re.I) is not None)

        check("...and put back afterwards",
              re.search(r"LONGI\s+ON[^\n]*\n[^\n]*1D4C[^\n]*\n\s*LONGI\s+OFF",
                        text, re.I) is not None)

        a2 = subprocess.run([args.asmiigs, out, "-o", rt], capture_output=True,
                            text=True, timeout=120, errors="replace")
        if a2.returncode != 0:
            check("the emitted source reassembles", False,
                  (a2.stdout + a2.stderr)[-400:])
        else:
            orig, back = segment_code(omf), segment_code(rt)
            ok = (orig and back and len(orig) == len(back) and
                  all(x[1] == y[1] for x, y in zip(orig, back)))
            check("reassembly reproduces the original bytes", bool(ok),
                  "" if ok else "%s vs %s"
                  % ([len(x[1]) for x in (orig or [])],
                     [len(y[1]) for y in (back or [])]))

    if failures:
        print("FAIL: width_anchor - %d assertion(s): %s"
              % (len(failures), failures))
        return 1
    print("PASS: an instruction is not decoded across a known label")
    return 0


if __name__ == "__main__":
    sys.exit(main())
