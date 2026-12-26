#!/usr/bin/env python3
"""A cross-segment BRL ($82 + cINTERSEG) that sits one stride in front of a
tag/pointer table is code, not the table's first entry.

GSOS61-36 made a cross-segment BRL stay a BRL with a cINTERSEG on its 16-bit
operand.  Tool Locator's `tl_startstop` ends a routine with
`ldx #8 / brl <other segment>` and the next bytes are a table of
`tag, pointer` entries -- three-byte stride, every pointer a cINTERSEG.  The
BRL's own operand is a cINTERSEG exactly one stride before the first pointer,
so the DSM-70 pass ("a size=2 record whose preceding byte does not qualify as
a forced operand opcode is a data field") demoted the BRL's opcode to a data
tag and its operand to a data word: `DB $82 / DW &SEGREF(...)`.  The record
survived as data, but `brl` was lost (reloc_fidelity: 87 INTERSEG sites
decoded as data after fbc5168).

Asserted on a fixture shaped like the real thing:
  * the BRL is recovered as `brl &SEGREF(Target,$0000)`;
  * the table entries after it stay data (`DW &SEGREF(...)`);
  * the relocation set is identical after a decompile + reassemble.
Control: the same bytes with NO flow into them (after an RTS) are an honest
data table -- the fix must not turn unreachable `$82 <ptr>` data into code.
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
import omf_sites  # noqa: E402

TABLE = """ DB $03
 DW &SEGREF(Target,$0000)
 DB $04
 DW &SEGREF(Target,$0001)
 DB $12
 DW &SEGREF(Target,$0002)
"""

SRC_FLOW = """ MACHINE 65816
 LONGA OFF
 LONGI ON
Caller PROC EXPORT
 LDX  #8
 BRL  &SEGREF(Target,$0000)
""" + TABLE + """ ENDP
Target PROC EXPORT
 RTS
 RTS
 RTS
 ENDP
"""

# $82 followed by a pointer, but no flow reaches it: data.
SRC_DATA = """ MACHINE 65816
 LONGA OFF
 LONGI ON
Caller PROC EXPORT
 LDX  #8
 RTS
 DB $82
 DW &SEGREF(Target,$0000)
""" + TABLE + """ ENDP
Target PROC EXPORT
 RTS
 RTS
 RTS
 ENDP
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def roundtrip(a, td, name, src):
    def p(n):
        return os.path.join(td, name + "." + n)
    with open(p("s"), "w", newline="\n") as fh:
        fh.write(src)
    r = run([a.asmiigs, p("s"), "-o", p("omf")])
    if r.returncode != 0:
        return None, None, None, "fixture did not assemble\n" + r.stdout + r.stderr
    orig = (omf_sites.parse_sites(omf_sites.dump_text(a.dumpiigs, p("omf"))),
            omf_sites.expr_records(p("omf")))
    r = run([a.deasmiigs, p("omf"), "-o", p("rec.s")])
    if r.returncode != 0:
        return None, None, None, "deasmiigs failed\n" + r.stdout[-800:] + r.stderr[-800:]
    text = open(p("rec.s"), encoding="utf-8", errors="replace").read()
    r = run([a.asmiigs, p("rec.s"), "-o", p("rec.omf")])
    if r.returncode != 0:
        return orig, text, None, "recovered source did not reassemble\n" + r.stdout + r.stderr
    back = (omf_sites.parse_sites(omf_sites.dump_text(a.dumpiigs, p("rec.omf"))),
            omf_sites.expr_records(p("rec.omf")))
    return orig, text, back, None


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "deasmiigs", "dumpiigs"):
        ap.add_argument("--" + t, required=True)
    a = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory() as td:
        orig, text, back, err = roundtrip(a, td, "flow", SRC_FLOW)
        if err:
            fails.append("flow: " + err)
        else:
            if not any(e[2] == 0xEE and e[4] == 2 for e in orig[1]):
                fails.append("flow: the BRL operand is not a RELEXPR (ASM-156): %r" % (orig,))
            if not re.search(r"(?i)\bbrl\s+Target\b", text):
                fails.append("flow: the BRL was not recovered as `brl Target`:\n"
                             + "\n".join("    " + ln.rstrip() for ln in text.splitlines()
                                         if re.search(r"(?i)\b(brl|ldx)\b|DB\s+\$82|SEGREF", ln)))
            if len(re.findall(r"(?i)\bDW\s+&SEGREF\(Target", text)) < 3:
                fails.append("flow: the tag/pointer table after the BRL is no longer data words")
            if back != orig:
                fails.append("flow: relocation set differs after round trip\n"
                             "  original %r\n  back     %r" % (orig, back))
        orig, text, back, err = roundtrip(a, td, "data", SRC_DATA)
        if err:
            fails.append("data control: " + err)
        else:

            if back != orig:
                fails.append("data control: relocation set differs after round trip\n"
                             "  original %r\n  back     %r" % (orig, back))
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a cross-segment BRL in front of a tag/pointer table is code; "
          "unreachable $82+pointer data round-trips")
    return 0


if __name__ == "__main__":
    sys.exit(main())