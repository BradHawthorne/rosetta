#!/usr/bin/env python3
"""A segment that opens with `rep #$30` is decoded native.  Ledger DSM-111.

With no width stated on the command line, deasmiigs enters an object in
emulation unless its relocation records favour 16/16 (DSM-107).  A segment
with no records carries no such evidence and stayed in emulation, where REP
cannot clear M or X, so `rep #$30 / lda #$60EA` decoded as `lda #$EA` and the
rest of the segment fell out of step (noted while building DSM-109's test).
No code runs `rep #$30` expecting it to do nothing, so a leading REP that
clears both widths (before any SEP, XCE, PLP or control transfer) now enters
the segment native.

Checks (default options, decompile then reassemble):
  - `Hi PROC / rep #$30 / lda #$60EA / ldx #$1234 / rtl`: `lda #$60EA` is
    decoded whole and the bytes round-trip;
  - the same after a `php` and a `nop`;
  - the DSM-109 shape: `Lo` (ORG $6800) `jsl Hi`; `Hi` (ORG $E0D000) opens
    with `rep #$30`;
  - controls: `sep #$30 / lda #$12 / rtl` and a segment that opens with
    `clc / xce / rep #$30` round-trip as before, and `--emulation` keeps the
    old 8-bit decode.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

M = "\t\tMACHINE\tM65816\n"
L16 = "\t\tLONGA\tON\n\t\tLONGI\tON\n"
L8 = "\t\tLONGA\tOFF\n\t\tLONGI\tOFF\n"
BODY16 = "\t\trep\t#$30\n" + L16 + "\t\tlda\t#$60EA\n\t\tldx\t#$1234\n\t\trtl\n\t\tENDP\n"
CASES = {
    "plain": (M + L8 + "Hi\t\tPROC\n" + BODY16 + "\t\tEND\n", True),
    "php_nop": (M + L8 + "Hi\t\tPROC\n\t\tphp\n\t\tnop\n" + BODY16 + "\t\tEND\n", True),
    "dsm109": (M + L8 + "Lo\t\tPROC\tEXPORT,ORG $6800\n\t\tjsl\tHi\n\t\trts\n\t\tENDP\n"
               "Hi\t\tPROC\tEXPORT,ORG $E0D000\n" + BODY16 + "\t\tEND\n", True),
    "sep": (M + L8 + "Hi\t\tPROC\n\t\tsep\t#$30\n\t\tlda\t#$12\n\t\tldx\t#$34\n"
            "\t\trtl\n\t\tENDP\n\t\tEND\n", False),
    "xce": (M + L8 + "Hi\t\tPROC\n\t\tclc\n\t\txce\n" + BODY16 + "\t\tEND\n", True),
}


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm111_") as td:
        for tag, (src, wide) in CASES.items():
            s, o = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".omf")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = run([a.asmiigs, s, "-o", o])
            if r.returncode:
                fails.append("%s: did not assemble: %s" % (tag, (r.stderr or r.stdout)[-300:]))
                continue
            d, ro = os.path.join(td, tag + "_d.s"), os.path.join(td, tag + "_r.omf")
            r = run([a.deasmiigs, o, "-o", d])
            if r.returncode or not os.path.exists(d):
                fails.append("%s: did not decompile" % tag)
                continue
            text = open(d, encoding="utf-8", errors="replace").read()
            if wide and "#$60EA" not in text:
                fails.append("%s: lda #$60EA not decoded whole" % tag)
            r = run([a.asmiigs, d, "-o", ro])
            if r.returncode:
                fails.append("%s: decompile did not reassemble: %s" % (tag, (r.stderr or r.stdout)[-300:]))
                continue
            if [c for _, c in segment_code(o)] != [c for _, c in segment_code(ro)]:
                fails.append("%s: code bytes differ after the round trip" % tag)
        # --emulation still means emulation.
        o = os.path.join(td, "plain.omf")
        d = os.path.join(td, "emu.s")
        run([a.deasmiigs, o, "-o", d, "--emulation"])
        if os.path.exists(d) and "#$60EA" in open(d, encoding="utf-8", errors="replace").read():
            fails.append("--emulation: lda decoded 16-bit")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a segment that opens with rep #$30 is decoded native")
    return 0


if __name__ == "__main__":
    sys.exit(main())
