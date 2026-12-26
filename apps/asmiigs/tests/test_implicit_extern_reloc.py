#!/usr/bin/env python3
"""An undeclared name is an import in every operand form.  ASM-64.

ORCA/M makes a name its segment does not define an external reference for the
linker, and asmiigs says it does: "External reference: ext (treated as
external)".  Only a lone name was ever given a relocation (ASM-51, ASM-52), and
that one without its `^` shift.  Everything else assembled as a constant with
exit 0: `sta >ext+2` was `8F 02 00 00`, `ldy #ext+6` was `A0 06 00`,
`dc i4'ext+8'` was `08 00 00 00`, and `ldx #^ext` loaded the offset instead of
the bank.  cciigs leaves its runtime names undeclared, so `STA >~RealVal+2`
stored to $00:0002.

`IMPORT ext` produced all of them correctly.  The assertions:
  * the undeclared source's object carries exactly the records the IMPORT
    source's does, operand for operand;
  * each operand has its record, with the addend or the shift it was written
    with;
  * the name is still reported, and --strict-symbols still refuses it;
  * a label local to another segment, referenced with an addend, gets its
    record too (that is how ORCA scoping reaches the same path).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

BODY = (b"         sta  >ext\n"
        b"         sta  >ext+2\n"
        b"         lda  ext+4\n"
        b"         ldx  #^ext\n"
        b"         ldy  #ext+6\n"
        b"         pea  ^ext\n"
        b"         dc   i4'ext+8'\n"
        b"         dc   i2'ext+10'\n"
        b"         rtl\n"
        b"         END\n")
UNDECLARED = b"MAIN     START\n" + BODY
DECLARED = b"MAIN     START\n         IMPORT ext\n" + BODY

# (addend, shift) per operand, in emission order
WANT = [(0, 0), (2, 0), (4, 0), (0, -16), (6, 0), (0, -16), (8, 0), (10, 0)]

LOCAL = (b"ONE      START\n"
         b"         lda  other+2\n"
         b"         rtl\n"
         b"         END\n"
         b"TWO      START\n"
         b"other    lda  #1\n"
         b"         rtl\n"
         b"         END\n")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, timeout=180)


def records(dump):
    """The EXPR records of segment 1 as (label, addend, shift) tuples."""
    text = dump.decode("latin-1")
    seg = text[text.index("segment 1"):]
    out = []
    for block in re.split(r"\n(?=\s+\+\d+\s+\$)", seg):
        if "$EB EXPR" not in block:
            continue
        label = re.search(r"label=(\S+)", block)
        add = re.search(r"Value\s+\(\$81\)\s+value=\$([0-9A-F]+)\s*\n\s*\. Add", block)
        shift = re.search(r"Value\s+\(\$81\)\s+value=\$([0-9A-F]+)\s*\n\s*\. Shift", block)
        sv = int(shift.group(1), 16) if shift else 0
        out.append((label.group(1) if label else None,
                    int(add.group(1), 16) if add else 0,
                    sv - (1 << 32) if sv & 0x80000000 else sv))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    bad = 0

    def check(ok, msg):
        nonlocal bad
        print(("PASS " if ok else "FAIL ") + msg)
        bad += 0 if ok else 1

    with tempfile.TemporaryDirectory(prefix="implext_") as t:
        objs = {}
        for name, src in (("undeclared", UNDECLARED), ("declared", DECLARED),
                          ("local", LOCAL)):
            s = os.path.join(t, name + ".s")
            o = os.path.join(t, name + ".omf")
            with open(s, "wb") as f:
                f.write(src)
            r = run([a.asmiigs, s, "-o", o])
            check(r.returncode == 0, f"{name} assembles (rc={r.returncode})")
            if name == "undeclared":
                check(b"ext (treated as external)" in r.stdout + r.stderr,
                      "the undeclared name is still reported")
            d = run([a.dumpiigs, o])
            objs[name] = records(d.stdout) if d.returncode == 0 else []

        und, dec = objs["undeclared"], objs["declared"]
        check(dec == [("ext", ad, sh) for ad, sh in WANT],
              f"IMPORT form: every operand relocated with its addend/shift {dec}")
        check(und == dec, f"undeclared form carries the IMPORT form's records {und}")
        check(objs["local"] == [("other", 2, 0)],
              f"another segment's local label keeps its addend {objs['local']}")

        s = os.path.join(t, "undeclared.s")
        r = run([a.asmiigs, "--strict-symbols", s, "-o", os.path.join(t, "s.omf")])
        check(r.returncode != 0, f"--strict-symbols refuses it (rc={r.returncode})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
