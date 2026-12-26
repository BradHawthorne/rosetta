#!/usr/bin/env python3
"""An unreached segment whose opening runs into traced code is decoded.
Ledger DSM-114.

Events' `Mouse` (`rep #$30 / pea $0000 / ldx #$1F03 / jsl $E10000 / ...`)
is an exported entry that nothing in its object calls.  Its opening has no
record and ends in a `bra`, so neither DSM-112 rule accepted it, and it came
out a `DB` run up to `Mouse2`, a label the tracer had reached from elsewhere.
DSM-114 accepts an opening of at least two instructions that, decoded
straight from the segment start, arrives at an instruction start the tracer
decoded in the same M/X state -- data seldom lands on the exact boundary of
traced code in the same width.

Checks (default options):
  - `Entry2 PROC EXPORT` (no records before `Mid`, which Main calls) opens
    `rep #$30` and decodes `ldx #$1F03`;
  - `Mask PROC` (`dc.b $FF,$7F,$3F,$1F,$0F,$07,$03,$01`), followed by code
    nothing reaches through it, stays data;
  - the decompile reassembles to the same code bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tON
\t\tLONGI\tON
Main\t\tPROC\tEXPORT
\t\tlda\t#Tab
\t\tsta\t$10
\t\tldy\t#Tab+2
\t\tjsl\tMid
\t\tlda\t#$1234
\t\tjsl\tMid
\t\tlda\t#Tab+4
\t\trtl
Tab\t\tdc.w\t1,2,3
\t\tENDP
Entry2\t\tPROC\tEXPORT
\t\tENTRY\tMid
\t\trep\t#$30
\t\tpea\t$0000
\t\tldx\t#$1F03
\t\tjsl\t$E10000
Mid\t\tpla
\t\tsta\t$12
\t\tbra\tMid
\t\tENDP
Mask\t\tPROC
\t\tdc.b\t$FF,$7F,$3F,$1F,$0F,$07,$03,$01
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def body(text, name):
    """Code lines of `name PROC` up to its ENDP (comments and labels stripped)."""
    out, on = [], False
    for l in text.splitlines():
        if re.match(r"^%s\s+PROC\b" % re.escape(name), l):
            on = True
            continue
        if on and re.match(r"^\s+ENDP\b", l):
            break
        if on:
            s = re.sub(r"\s*;.*$", "", l).strip()
            if l[:1] not in ("", " ", "\t"):
                s = re.sub(r"^\S+\s*", "", s)
            # ASM-124: the ENTRY directive for Mid is not code.
            if s and not s.startswith("LONG") and not re.match(r"ENTRY\s", s):
                out.append(s)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm114_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        e2 = body(text, "Entry2")
        if not e2 or not re.match(r"rep\s+#\$30\b", e2[0]):
            fails.append("Entry2 opens with %r, want rep #$30" % (e2[:1],))
        if not any(re.match(r"ldx\s+#\$1F03\b", x) for x in e2):
            fails.append("Entry2 does not decode ldx #$1F03: %r" % e2[:6])
        mask = body(text, "Mask")
        if mask and re.match(r"^[a-z]{3}\b", mask[0]):
            fails.append("Mask decoded as an instruction: %r" % mask[0])
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        elif [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
            fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: an unreached opening that runs into traced code is decoded")
    return 0


if __name__ == "__main__":
    sys.exit(main())
