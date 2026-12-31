#!/usr/bin/env python3
"""A redefined EQU, and an @-label used outside its scope, follow the rule of
the file's own dialect.  Ledger ASM-194.

ORCA/M 2.0 p. 472 (CPW for APW): "Duplicate Label [4]" -- any second
definition, with or without the same value, is an error; the first definition
is the one used.  MPW 3.0 p. 68: an EQU "may not be redefined in another EQU
directive within its scope, with the one exception that an EQU with the same
value generates a warning"; p. 16, global identifiers must be unique.
MPW 3.0 p. 17: an @-label's scope ends at the nearest label that does not
begin with @, and @-labels "can't be used ... outside modules"; p. 16, every
label is declared or defined before use -- so an @-name with no definition in
scope is an error, never an import.  ORCA/M has no @-labels (p. 24), and an
undefined name there is an external the linker resolves (pp. 304, 483).

A duplicate CODE label keeps the MULTIDEF warning: that rule is staged until
other tools stop emitting such source (ledger "ASM-194 (staged)").

Dialect: .aii is MPW, .asm is ORCA (as the corpus harness selects it).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

CASES = [
    # name, file, source, expected rc, must-match regexes, must-not-match
    ("MPW EQU, other value: error", "a.aii",
     "x equ 1\nx equ 2\nmain proc\n lda #x\n rtl\n endp\n end\n",
     1, [r"a\.aii:2: error: EQU 'x' is already defined at .*a\.aii:1.*MPW 3\.0 pp\. 16, 68"], []),
    ("MPW EQU, same value: warning", "b.aii",
     "x equ 1\nx equ 1\nmain proc\n lda #x\n rtl\n endp\n end\n",
     0, [r"b\.aii:2: warning: 'x' is redefined by an EQU of the same value.*MPW 3\.0 p\. 68"],
     [r"\berror:"]),
    ("ORCA EQU, same value: Duplicate Label", "c.asm",
     "x equ 1\nx equ 1\nmain start\n lda #x\n rtl\n end\n",
     1, [r"c\.asm:2: error: Duplicate Label 'x'.*ORCA/M 2\.0 p\. 472, error level 4"], []),
    ("ORCA EQU, other value: Duplicate Label", "d.asm",
     "x equ 1\nx equ 2\nmain start\n lda #x\n rtl\n end\n",
     1, [r"d\.asm:2: error: Duplicate Label 'x'.*p\. 472"], []),
    ("MPW @-label out of scope: error", "e.aii",
     "main proc\n@a lda #1\nnext lda @a\n rtl\n endp\n end\n",
     1, [r"@-label '@a' is not defined in this scope.*MPW 3\.0 pp\. 16-17"],
     [r"treated as external"]),
    ("ORCA undefined name: external", "f.asm",
     "main start\n jsl lab1\n rtl\n end\n",
     0, [r"External reference: lab1 \(treated as external\)"], [r"\berror:"]),
    ("code label twice: still the staged warning", "g.aii",
     "main proc\nlab lda #1\nlab lda #2\n rtl\n endp\n end\n",
     0, [r"warning: MULTIDEF '\S*lab'"], [r"\berror:"]),
]


# A repeated include has the SAME source file and line in pass 1.
# It is a second definition, not the next layout pass of the first.
STRICT = [
    ("same PROC", "direct.s",
     "main start\nen_read nop\n sta en_read\nen_read dc i1'0'\n end\n",
     1, [r"Duplicate label 'en_read'.*direct\.s:2"], []),
    ("duplicate across INCLUDEs", "distinct.s",
     "main start\n include 'one.inc'\n sta en_read\n include 'two.inc'\n end\n",
     1, [r"Duplicate label 'en_read'.*one\.inc:1.*two\.inc"], []),
    ("same INCLUDE twice", "same.s",
     "main start\n include 'one.inc'\n sta en_read\n include 'one.inc'\n end\n",
     1, [r"Duplicate label 'en_read'.*one\.inc:1"], []),
    ("same offset", "samepc.asm",
     "main start\nlab\nlab nop\n end\n",
     1, [r"Duplicate label 'lab'.*samepc\.asm:2"], []),
    ("same INCLUDE in different PROCs", "distinct.aii",
     "A1 PROC\n include 'one.inc'\n rts\n ENDP\nB1 PROC\n include 'one.inc'\n rts\n ENDP\n END\n",
     0, [], [r"Duplicate label|MULTIDEF"]),
    ("macro locals and branch settling", "local.aii",
     " MACRO\n emitbody\n@skip nop\n bra @skip\n MEND\nCode PROC\n bra later\n emitbody\n emitbody\nlater rts\n ENDP\n END\n",
     0, [], [r"Duplicate label|MULTIDEF"]),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    fails = []
    with tempfile.TemporaryDirectory(prefix="asm194_") as td:
        for fn, body in (("one.inc", "en_read nop\n"), ("two.inc", "en_read dc i1'0'\n")):
            with open(os.path.join(td, fn), "w", newline="\n") as fh:
                fh.write(body)
        for case in CASES + STRICT:
            name, fn, src, want_rc, must, mustnot = case
            opts = ["--strict-symbols"] if case in STRICT else []
            s = os.path.join(td, fn)
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = subprocess.run([asm, *opts, s, "-o", s + ".omf"], capture_output=True,
                               text=True, timeout=120, errors="replace", cwd=td)
            out = r.stdout + r.stderr
            bad = []
            if opts and os.path.exists(s + ".omf") == bool(want_rc):
                bad.append("unexpected object output or missing object")
            if (r.returncode != 0) != (want_rc != 0):
                bad.append("rc %d, want %s" % (r.returncode, "failure" if want_rc else "0"))
            bad += ["missing /%s/" % p for p in must if not re.search(p, out)]
            bad += ["unexpected /%s/" % p for p in mustnot if re.search(p, out, re.I)]
            if bad:
                fails.append("%s: %s\n      output: %s" % (name, "; ".join(bad),
                                                          out.strip()[-400:]))
            else:
                print("  PASS  " + name)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: redefinitions and @-label scope follow each dialect's rule")
    return 0


if __name__ == "__main__":
    sys.exit(main())