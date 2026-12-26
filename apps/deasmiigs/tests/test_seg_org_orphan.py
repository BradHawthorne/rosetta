#!/usr/bin/env python3
"""A mid-instruction label in an ORG'd segment is EQU'd at its real address.  Ledger DSM-109.

A label deasmiigs cannot land on (the target of a branch into the middle of an
instruction) is emitted as an `EQU` at the top of the file.  DSM-38 rebased it
from the flat image to its segment -- image base plus the offset in the
segment -- because a relocatable PROC assembles from the image base.  An ORG'd
PROC (DSM-108) assembles from its own ORG.  GQuit's `seg_e0` is ORG $E0D000:
an orphan EQU'd at its flat $88C4 put `bpl` out of range, asmiigs relaxed it
to `bmi *+3 / brl`, and the segment grew three bytes, moving every address
after it.

Checks (synthetic): segment `Hi`, ORG $E0D000, reached by an intersegment
`jsl` from an ORG $6800 first segment, branches back into the middle of its
own `lda $60EA`.  The orphan is EQU'd at $E0D001, and `Hi` reassembles to the
same bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SYNTH = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\n"
         "Lo\t\tPROC\tEXPORT,ORG $6800\n\t\tjsl\tHi\n\t\trts\n\t\tENDP\n"
         "Hi\t\tPROC\tEXPORT,ORG $E0D000\n"
         "x\t\tlda\t$60EA\n\t\tbne\tx+1\n\t\trtl\n\t\tENDP\n\t\tEND\n")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm109_") as td:
        s, omf = os.path.join(td, "synth.s"), os.path.join(td, "synth.omf")
        out, rt = os.path.join(td, "synth.dis.s"), os.path.join(td, "synth.rt.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SYNTH)
        r = run([a.asmiigs, s, "-o", omf])
        if r.returncode:
            print("FAIL: synthetic source did not assemble\n" + (r.stderr or r.stdout)[-400:])
            return 1
        orig = dict(segment_code(omf) or [])
        if orig.get("Hi", b"").hex() != "adea60d0fc6b":
            print("FAIL: synthetic Hi is %s, want adea60d0fc6b" % orig.get("Hi", b"").hex())
            return 1
        r = run([a.deasmiigs, omf, "-o", out])
        if r.returncode:
            print("FAIL: deasmiigs failed\n" + (r.stderr or r.stdout)[-400:])
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        m = re.search(r"^(\w+)\s+EQU\s+\$([0-9A-F]+)", text, re.M)
        if not m:
            fails.append("no orphan EQU emitted")
        elif int(m.group(2), 16) != 0xE0D001:
            fails.append("orphan %s EQU $%s, want $E0D001" % (m.group(1), m.group(2)))
        r = run([a.asmiigs, out, "-o", rt])
        if r.returncode:
            fails.append("reassembly failed: " + (r.stderr or r.stdout)[-400:])
        else:
            got = dict(segment_code(rt) or []).get("Hi", b"")
            if got != orig["Hi"]:
                fails.append("Hi reassembled to %s, want %s" % (got.hex(), orig["Hi"].hex()))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: an orphan in an ORG'd segment is EQU'd at its real address")
    return 0


if __name__ == "__main__":
    sys.exit(main())
