#!/usr/bin/env python3
"""An import inside parentheses, or next to another base, is never dropped.
Ledger ASM-233.

`LDA 1+(ENDPROG)` assembled as LDA $01 (direct page, no reference), `DC A2'3+(X)'`
as 3, and `LDA A41+(ENDPROG-A41-2)-1` as the constant $FFFD: the import was read
as 0 with only the "External reference" warning.  ASM-217 taught the relocation
scan that a parenthesised group is additive; the import scan (ASM-213/218) was
not.  ORCA/M: "If any term in the expression is a label that must be relocated,
the expression itself must also be relocated" (Assembler Reference p. 309).
MPW with IMPORT did the same.  (An import beside another base, `A41+ENDPROG`,
still keeps one of them: the follow-up recorded with ASM-233.)
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

BASE = 0x2000
EXT = "DEFS     START\nENDPROG  GEQU  $1234\n         RTL\n         END\n"
A41 = "A41      START\n         RTL\n         END\n"
GOOD = {
    # (dialect flag, source, expected bytes in the linked image)
    "orca_paren": (["--dialect-orca"], A41 + "SC       START\n         LDA   1+(ENDPROG)\n         END\n",
                   b"\xad\x35\x12"),
    "orca_dc": (["--dialect-orca"], A41 + "SC       START\n         DC    A2'3+(ENDPROG)'\n         END\n",
                b"\x37\x12"),
    "orca_cancel": (["--dialect-orca"],
                    A41 + "SC       START\n         LDA   A41+(ENDPROG-A41-2)-1\n         END\n",
                    b"\xad\x31\x12"),
    "default_paren": ([], A41 + "SC       START\n         LDA   1+(ENDPROG)\n         END\n",
                      b"\xad\x35\x12"),
    "mpw_paren": ([], "         CASE  ON\n         IMPORT ENDPROG\nSC       PROC\n"
                      "         LDA   1+(ENDPROG)\n         DC.W  3+(ENDPROG)\n         ENDP\n         END\n",
                  b"\xad\x35\x12\x37\x12"),
}


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        ext_s, ext_o = os.path.join(tmp, "ext.asm"), os.path.join(tmp, "ext.omf")
        with open(ext_s, "w", newline="\n") as f:
            f.write(EXT)
        r = run([a.asmiigs, "--dialect-orca", ext_s, "-o", ext_o])
        if r.returncode != 0:
            check(False, "ext: assemble", (r.stdout + r.stderr).strip()[:300])
            print("%d failure(s)" % fails)
            return 1
        for case, (flags, src, want) in GOOD.items():
            ext = ".aii" if case.startswith("mpw") else ".asm"
            s, o, b = (os.path.join(tmp, case + x) for x in (ext, ".omf", ".bin"))
            with open(s, "w", newline="\n") as f:
                f.write(src)
            r = run([a.asmiigs] + flags + [s, "-o", o])
            if r.returncode != 0:
                check(False, case + ": assemble", (r.stdout + r.stderr).strip()[:300])
                continue
            r = run([a.linkiigs, o, ext_o, "--format", "binary", "--base", hex(BASE), "-o", b])
            if r.returncode != 0:
                check(False, case + ": link", (r.stdout + r.stderr).strip()[:300])
                continue
            bb = open(b, "rb").read()
            check(want in bb, case + ": the import reaches the link (%s)" % want.hex(" "), bb[:32].hex(" "))
        s, o = os.path.join(tmp, "cancel_ok.asm"), os.path.join(tmp, "cancel_ok.omf")
        with open(s, "w", newline="\n") as f:
            f.write(A41 + "SC       START\n         LDA   ENDPROG-ENDPROG+A41\n         END\n")
        r = run([a.asmiigs, "--dialect-orca", s, "-o", o])
        check(r.returncode == 0, "cancel_ok: an import that cancels itself leaves A41",
              (r.stdout + r.stderr).strip()[:300])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())