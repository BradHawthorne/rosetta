#!/usr/bin/env python3
"""@-local labels defined by EQU, and an EQU name ending the @ scope.

First-principles plan step 1 (FIRST_PRINCIPLES_2026-10-25.md sections 1.1/1.2).

1. `@31 equ *` (or `equ *+1`, `equ $1234`) defines a LABEL whose value is the
   address / value, scoped like every other @ local.  A reference `@31` used
   to read the label's NAME as an octal literal (31 octal = $19) and the EQU
   itself was entered as a global, so the same @n EQU in two routines was a
   MULTIDEF.  63 firmware files define 1,221 such locals.  `@17` with no such
   local in scope stays the octal literal.

2. A label field that is not an @/. local ends the @ scope once the line has
   been evaluated - for an EQU too (not for SET, which names a variable).  The operand sees the old scope (the
   GSOS61-34 rule, test_local_equ.py); the next line sees a new one.  A corpus
   census (41 files) shows the previous 'an EQU never ends a scope' model is
   refuted by real sources that redefine @name after an EQU.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")

HEAD = "\tmachine m65816\n\tlonga on\n\tlongi on\n"

SRC_BIND = HEAD + """\
Main\tPROC
\tnop
\tnop
@31\tequ\t*
\tnop
\tdc.w\t@31
@32\tequ\t*+1
\tdc.w\t@32
@33\tequ\t$1234
\tdc.w\t@33
\tdc.w\t@41
@41\tequ\t*
\tdc.w\t@17
\trts
\tENDP
Next\tPROC
\tnop
@31\tequ\t*
\tdc.w\t@31
\trts
\tENDP
\tEND
"""
# @31 = 2, @32 = 6, @33 = $1234, forward @41 = 11, unbound @17 = octal 15.
BIND = {
    "MAIN": bytes.fromhex("EA EA EA 02 00 06 00 34 12 0B 00 0F 00 60"),
    "NEXT": bytes.fromhex("EA 01 00 60"),
}

SRC_SCOPE = HEAD + """\
Main\tPROC
@a\tdc.w\t$1111
k1\tequ\t@a+2
@a\tdc.w\t$2222
\tdc.w\t@a
\tdc.w\tk1
@v\tdc.w\t$3333
tmp\tset\t7
\tdc.w\t@v
\tdc.w\ttmp
\trts
\tENDP
\tEND
"""
# k1 = 2 (its operand saw the first @a); the second @a (offset 2) is a new
# scope, no MULTIDEF; `dc.w @a` is 2, `dc.w k1` is 2.  `tmp set 7` names a
# variable, not a label: it does not end the scope, so `@v` (offset 8) is still
# visible after it.
SCOPE = {"MAIN": bytes.fromhex("11 11 22 22 02 00 02 00 33 33 08 00 07 00 60")}


def main() -> int:
    if not ASM or not os.path.exists(ASM):
        print("SKIP: ASMIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + detail) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="rosetta-at-equ-") as td:
        for tag, src_text, want in (("bind", SRC_BIND, BIND),
                                    ("scope", SRC_SCOPE, SCOPE)):
            src = os.path.join(td, tag + ".s")
            omf = os.path.join(td, tag + ".omf")
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(src_text)
            r = subprocess.run([ASM, src, "-o", omf], capture_output=True,
                               text=True, errors="replace", timeout=60)
            text = (r.stdout + r.stderr).strip()
            check(tag + ": assembles", r.returncode == 0 and os.path.exists(omf),
                  "rc=%d %s" % (r.returncode, text[-200:]))
            check(tag + ": no warning", "arning" not in text and "MULTIDEF" not in text,
                  text[-300:])
            segs = segment_code(omf) if r.returncode == 0 and os.path.exists(omf) else []
            by_name = {n.upper(): c for n, c in segs}
            for name, bytes_want in want.items():
                got = by_name.get(name)
                check("%s: %s" % (tag, name), got == bytes_want,
                      "want %s got %s" % (
                          bytes_want.hex(" ").upper(),
                          got.hex(" ").upper() if got is not None else
                          "missing (have %s)" % ", ".join(by_name)))

    print()
    if failures:
        print("FAIL: at_equ_scope - %d assertion(s)" % len(failures))
        return 1
    print("PASS: at_equ_scope")
    return 0


if __name__ == "__main__":
    sys.exit(main())