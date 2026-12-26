#!/usr/bin/env python3
"""Adjacent string and hex literals are ONE literal in Rez.

Source of the rule: the MPW Rez language (Apple, "Building and Managing Programs in MPW", Rez chapter) and Apple's
own tools' output: DeRez prints long data as

    $"0000 0000 0000 0000" $"FFFF"

(no comma), and every .r file of the GSOS tree that fills a 'rIcon' / 'rAlertString' / 'rPString' body does the same.
A string literal is one or more quoted or hex-quoted literals written one after another; the value is their
concatenation, whichever mix of the two forms is used.  A comma starts the next FIELD.

The collector kept each literal as its own field value, so `$"AABB" $"CCDD"` was two fields and the encoder consumed
only the first (16 of the 53 Rez roots stopped at 'body does not match its template', found by the corpus sweep).

Checked by the compiled bytes of a self-contained template, so no Apple header is needed:
  * hex + hex, string + string, hex + string, three literals, a literal split across lines;
  * commas still separate fields (the next field takes the next literal);
  * the single-literal forms still compile to the same bytes.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
# A IIGS resource type is a number (ledger REZ-04): the fixtures' type names
# are #defined, as Types.rez defines Apple's.
TYPE_DEFS = "#define rAdj1 $8100\n#define rAdj2 $8101\n"


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def compile_r(src):
            p = os.path.join(td, "t.r")
            out = os.path.join(td, "t.res")
            if os.path.exists(out):
                os.remove(out)
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(TYPE_DEFS + src)
            r = subprocess.run([REZ, "-v", p, "-o", out], capture_output=True, text=True, timeout=120, cwd=td)
            blob = open(out, "rb").read() if os.path.exists(out) else b""
            return r, blob

        # the body is hex string; integer fields on both sides pin where it starts and ends
        hdr = "type rAdj1 { integer; hex string; integer; };\n"
        cases = [
            ("hex + hex", '$"AABB" $"CCDD"', bytes.fromhex("AABBCCDD")),
            ("hex + hex + hex", '$"01" $"02" $"03"', bytes.fromhex("010203")),
            ("hex split across lines", '$"AA BB"\n   $"CC DD"', bytes.fromhex("AABBCCDD")),
            ("single hex literal unchanged", '$"AABBCCDD"', bytes.fromhex("AABBCCDD")),
            ("string + string", '"ab" "cd"', b"abcd"),
            ("string + hex", '"ab" $"4344"', b"abCD"),
            ("hex + string", '$"6162" "cd"', b"abcd"),
        ]
        for label, lit, want in cases:
            r, b = compile_r(hdr + "resource rAdj1 (1) { 1, %s, 2 };\n" % lit)
            body = b"\x01\x00" + want + b"\x02\x00"
            check(label, r.returncode == 0 and body in b,
                  "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-90:]))

        # a comma still ends the literal: two string FIELDS, each concatenated on its own
        hdr2 = "type rAdj2 { pstring; pstring; };\n"
        r, b = compile_r(hdr2 + "resource rAdj2 (1) { \"ab\" \"cd\", \"ef\" };\n")
        check("comma ends the literal (pstring, pstring)",
              r.returncode == 0 and b"\x04abcd\x02ef" in b,
              "rc=%d %s" % (r.returncode, (r.stdout + r.stderr).strip()[-90:]))

        # the data statement already appended adjacent literals; it must keep doing so
        r, b = compile_r("data $8001 (1) { $\"AABB\" $\"CCDD\" };\n")
        check("data statement: adjacent hex literals", r.returncode == 0 and bytes.fromhex("AABBCCDD") in b,
              "rc=%d" % r.returncode)

    for f in failures:
        print("FAIL:", f)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())