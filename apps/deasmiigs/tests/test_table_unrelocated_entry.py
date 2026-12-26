#!/usr/bin/env python3
"""An address-table candidate must not swallow unrelocated words.

deasmiigs recognises "3+ consecutive 16-bit values that name a symbol or point
at known code" as an address table.  After a relocated word, the bytes
`F0 13 4A 2C` read as `DW $13F0 / DW $2C4A` -- both values land on code -- so
the `2C` of a `BIT abs` whose operand is a cINTERSEG record became the high
byte of a table entry, the operand became `cmp $00`, and the relocation was
lost.  This is the last MISSING site of the reloc_fidelity corpus (IW
Draftprocs+0x81, a SUPER-carried R2).

An object file emits a record for every address word it stores, so in an object
a table that starts at a record is a table of relocated pointers and an entry
without a record is a constant.  Asserted on a fixture shaped like the real
thing (two PROCs placed at $13F0 and $2C4A in one SEG, unreachable bytes in
front of them):
  * the BIT is recovered with its `&SEGREF` operand (the SEG is named `Other`);
  * the relocation set is identical after a decompile + reassemble.
Control: a real table of three relocated pointers is still a table and still
round-trips.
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

P1 = 0x13F0 - 13        # RTS + 12 bytes of table/instruction in front of CodeA
P2 = 0x2C4A - 0x13F0 - 1

SRC_BIT = """ MACHINE 65816
 LONGA OFF
 LONGI ON
 SEG Main
Caller PROC EXPORT
 RTS
 DB $38,$ED
 DW Here
 DB $F0,$13,$4A,$2C
 DW &SEGREF(Target,$00C5)
 DB $10,$01
 DS %d
 ENDP
CodeA PROC EXPORT
 RTS
 DS %d
 ENDP
CodeB PROC EXPORT
 RTS
Here DB 0
 ENDP
 SEG Other
Target PROC EXPORT
 DS $C5
 DB 1
 ENDP
""" % (P1, P2)

SRC_TABLE = """ MACHINE 65816
 LONGA OFF
 LONGI ON
 SEG Main
Caller PROC EXPORT
 RTS
 DW CodeA
 DW CodeB
 DW Here
 ENDP
CodeA PROC EXPORT
 RTS
 ENDP
CodeB PROC EXPORT
 RTS
Here DB 0
 ENDP
"""


def run(cmd, cwd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace", cwd=cwd)


def roundtrip(a, td, name, src):
    # deasmiigs auto-loads <input>.dproj and writes one: give each case its own dir
    d = os.path.join(td, name)
    os.makedirs(d)

    def p(n):
        return os.path.join(d, "m." + n)
    with open(p("s"), "w", newline="\n") as fh:
        fh.write(src)
    r = run([a.asmiigs, p("s"), "-o", p("omf")], d)
    if r.returncode != 0:
        return None, None, None, "fixture did not assemble\n" + r.stdout + r.stderr
    orig = omf_sites.parse_sites(omf_sites.dump_text(a.dumpiigs, p("omf")))
    r = run([a.deasmiigs, p("omf"), "-o", p("rec.s")], d)
    if r.returncode != 0:
        return None, None, None, "deasmiigs failed\n" + r.stdout[-800:] + r.stderr[-800:]
    text = open(p("rec.s"), encoding="utf-8", errors="replace").read()
    r = run([a.asmiigs, p("rec.s"), "-o", p("rec.omf")], d)
    if r.returncode != 0:
        return orig, text, None, "recovered source did not reassemble\n" + r.stdout + r.stderr
    back = omf_sites.parse_sites(omf_sites.dump_text(a.dumpiigs, p("rec.omf")))
    return orig, text, back, None


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "deasmiigs", "dumpiigs"):
        ap.add_argument("--" + t, required=True)
    a = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory() as td:
        orig, text, back, err = roundtrip(a, td, "bit", SRC_BIT)
        if err:
            fails.append("bit: " + err)
        else:
            if not re.search(r"(?i)\bbit\s+!?&SEGREF\((?:Target|Other),\$00C5\)", text):
                fails.append("bit: the BIT was not recovered with its SEGREF operand:\n"
                             + "\n".join("    " + ln.rstrip() for ln in text.splitlines()
                                         if re.search(r"(?i)\b(bit|cmp)\b|SEGREF|DW\s+\$(?!0000)", ln)))
            if back != orig:
                fails.append("bit: relocation set differs after round trip\n"
                             "  missing %r\n  extra   %r" % (sorted(set(orig) - set(back)),
                                                              sorted(set(back) - set(orig))))
        orig, text, back, err = roundtrip(a, td, "table", SRC_TABLE)
        if err:
            fails.append("table control: " + err)
        else:
            if "Address table" not in text:
                fails.append("table control: a table of three relocated pointers is no longer an address table")
            if back != orig:
                fails.append("table control: relocation set differs after round trip")
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: an unrelocated word is not an address-table entry; "
          "a relocated pointer table still is one")
    return 0


if __name__ == "__main__":
    sys.exit(main())