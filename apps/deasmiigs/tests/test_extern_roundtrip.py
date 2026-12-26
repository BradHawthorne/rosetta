#!/usr/bin/env python3
"""A reference to an external symbol must survive the round trip.  Ledger DSM-94.

An object names what it imports in expression records: `$EB EXPR` for an
operand or a data word (`jsl FarFn`, `pea ^DataW`, `dc a4'Tab4'`), `$EE
RELEXPR` for a branch displacement (`brl TailFn`, ASM-65).  deasmiigs read
none of them.  Every such operand came out as the placeholder the object stores
-- `jsl >$000000` -- so the reassembled object kept its code bytes and lost every
import, with both tools exiting 0.  Apple's `ControlMgr` has 27 and its decompile
has none.  The records were not width evidence either, so `lda #DataW` decoded
8-bit and the decode desynchronised.

Asserted on the RECORDS as well as the code bytes: the defect keeps the bytes.
The expression records of the original and the reassembly must be the same list
-- record type, data offset, width, origin and the expression itself.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402
from omf_sites import expr_records  # noqa: E402

SRC = """         MACHINE 65816
MAIN     PROC
         LONGA ON
         LONGI ON
         jsl   FarFn
         jsr   NearFn
         lda   DataW
         lda   DataW+4,x
         lda   DataW,y
         lda   >LongD
         sta   >LongD+2,x
         pea   ^DataW
         pea   DataW
         lda   #DataW
         ldx   #^DataW
         lda   #>DataW
         ldy   #DataW-2
         bcc   L1
         jmp   (Vec,x)
L1       bcc   L2
         brl   TailFn
L2       bcc   L3
         brl   TailFn+2
L3       per   PerD
         beq   BrFn
         bcc   L4
         jmp   JFn
L4       bcc   L5
         jml   JLFn
L5       rtl
Tables   dc    a4'Tab4'
         dc    i2'Tab2'
         dc    i2'Tab2+6'
         ENDP
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    args = ap.parse_args()
    bad = []

    def check(label, ok, detail=""):
        print("%s %s%s" % ("PASS" if ok else "FAIL", label,
                           ("\n     " + str(detail)) if detail and not ok else ""))
        if not ok:
            bad.append(label)

    with tempfile.TemporaryDirectory(prefix="dsm94_") as td:
        s, omf = os.path.join(td, "ext.s"), os.path.join(td, "ext.omf")
        back, rt = os.path.join(td, "back.s"), os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        before = expr_records(omf)
        kinds = {(op, w, o) for _, _, op, w, o, _ in before}
        if len(before) < 20 or (0xEE, 2, 2) not in kinds or (0xEB, 4, None) not in kinds:
            print("FAIL: the fixture does not carry the expression records it "
                  "exists for: %r" % (before,))
            return 1

        r = run([args.deasmiigs, omf, "-o", back])
        check("deasmiigs decompiles the object (exit %d)" % r.returncode,
              r.returncode == 0, (r.stdout + r.stderr)[-600:])
        if r.returncode != 0:
            print("\nFAIL: extern_roundtrip")
            return 1
        r = run([args.asmiigs, back, "-o", rt])
        check("the decompile reassembles (exit %d)" % r.returncode,
              r.returncode == 0, (r.stdout + r.stderr)[-600:])
        if r.returncode != 0:
            print("\nFAIL: extern_roundtrip")
            return 1

        check("the code bytes survive", segment_code(rt) == segment_code(omf),
              (segment_code(omf), segment_code(rt)))
        after = expr_records(rt)
        check("%d expression records survive (got %d)" % (len(before), len(after)),
              after == before,
              "\n     ".join("%s  ->  %s" % (x, y) for x, y in
                             zip(before + [None] * (len(after) - len(before)),
                                 after + [None] * (len(before) - len(after)))
                             if x != y))
        text = open(back, encoding="latin-1").read()
        for name in ("FarFn", "NearFn", "DataW", "LongD", "Vec", "TailFn",
                     "PerD", "BrFn", "JFn", "JLFn", "Tab4", "Tab2"):
            check("the decompile names %s" % name, name in text)

    print()
    if bad:
        print("FAIL: extern_roundtrip - %d assertion(s)" % len(bad))
        return 1
    print("PASS: extern_roundtrip")
    return 0


if __name__ == "__main__":
    sys.exit(main())
