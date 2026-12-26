#!/usr/bin/env python3
"""A SET inside a PROC is local to that PROC.  Ledger ASM-139.

A.U.G/Finder/verify.aii includes DP.equ (`handle equ deref+4`, $CA) and
Pascal.macros, whose InitFrame macro does `Handle set 4` (a type size).
VerifyMedium invokes InitFrame; ValidateFile, a later PROC, does
`lda <handle`.  Apple's shipped FINDER has `A5 CA` there: in MPW a symbol
defined inside a module is local to it, so the SET did not reach ValidateFile.
asmiigs kept one file-wide symbol, and every later `<handle` was $04.

Checks (listing bytes):
  - file `handle equ $CA`; PROC A `Handle set 4` then `lda <handle` is A5 04;
    PROC B's `lda <handle` is A5 CA;
  - the same with the SET inside a macro invoked in A (the InitFrame shape);
  - the same with both PROCs in one load segment (`SEG 'Verify'`, as verify.aii);
  - a SET counter inside one PROC still counts (`n set 1`, `n set n+1`: #2);
  - a file-scope SET is seen in every PROC (#7);
  - a file-scope SET after an ENDP is not shadowed by the previous PROC's own SET
    (Finder common.aii: DefineStack `DummyPC SET 1`, then `ctlPtr long`).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

HEAD = "\tMACHINE\tM65816\n\tLONGA\tON\nhandle\tequ\t$CA\n"
DIRECT = HEAD + ("A\tPROC\nHandle\tset\t4\n\tlda <handle\n\trtl\n\tENDP\n"
                 "B\tPROC\n\tlda <handle\n\trtl\n\tENDP\n\tEND\n")
BYMACRO = HEAD + ("\tMACRO\n\tInitFrame\nHandle\tset\t4\n\tENDM\n"
                  "A\tPROC\n\tInitFrame\n\tlda <handle\n\trtl\n\tENDP\n"
                  "B\tPROC\n\tlda <handle\n\trtl\n\tENDP\n\tEND\n")
SEGSHARED = HEAD + ("\tSEG\t'Verify'\n"
                     "A\tPROC\nHandle\tset\t4\n\tlda <handle\n\trtl\n\tENDP\n"
                     "B\tPROC\n\tlda <handle\n\trtl\n\tENDP\n\tEND\n")
COUNTER = HEAD + ("k\tset\t7\n"
                  "A\tPROC\nn\tset\t1\nn\tset\tn+1\n\tlda #n\n\tlda #k\n\trtl\n\tENDP\n"
                  "B\tPROC\n\tlda #k\n\trtl\n\tENDP\n\tEND\n")
# Finder common.aii: DefineStack (`DummyPC SET 1`) and `ctlPtr long` (`ctlPtr equ DummyPC`) run at
# file scope after an ENDP; the previous PROC's own DummyPC must not shadow them.
AFTER_ENDP = HEAD + ("A\tPROC\nDummyPC\tset\t$18\n\tlda #DummyPC\n\trtl\n\tENDP\n"
                     "DummyPC\tset\t1\nctlPtr\tequ\tDummyPC\n"
                     "B\tPROC\n\tlda #ctlPtr\n\trtl\n\tENDP\n\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-setl-") as tmp:
        def lst(name, src):
            p = os.path.join(tmp, name + ".aii")
            open(p, "w", encoding="ascii", newline="\n").write(src)
            l = os.path.join(tmp, name + ".lst")
            r = subprocess.run([a.asmiigs, p, "-o", os.path.join(tmp, name + ".omf"), "-l", l],
                               capture_output=True, text=True)
            text = open(l, encoding="utf-8", errors="replace").read() if os.path.isfile(l) else ""
            return r, text

        for tag, src in (("direct", DIRECT), ("macro", BYMACRO), ("PROCs in one SEG", SEGSHARED)):
            r, t = lst(tag, src)
            got = [m.upper() for m in re.findall(r"\bA5 ([0-9A-Fa-f]{2})\s+lda\s+<handle", t)]
            check(f"{tag}: A sees its SET (04), B sees the file EQU (CA)",
                  r.returncode == 0 and got == ["04", "CA"], f"{got} {(r.stdout + r.stderr).strip()[-160:]}")
        r, t = lst("counter", COUNTER)
        got = [m.upper() for m in re.findall(r"\bA9 ([0-9A-Fa-f]{2}) 00\s+lda\s+#", t)]
        check("a SET counter in one PROC counts (#2); a file SET is seen in every PROC (#7, #7)",
              r.returncode == 0 and got == ["02", "07", "07"], f"{got} {(r.stdout + r.stderr).strip()[-160:]}")
        r, t = lst("after_endp", AFTER_ENDP)
        got = [m.upper() for m in re.findall(r"\bA9 ([0-9A-Fa-f]{2}) 00\s+lda\s+#", t)]
        check("a file-scope SET after ENDP is not shadowed by the previous PROC's (#18 in A, #1 in B)",
              r.returncode == 0 and got == ["18", "01"], f"{got} {(r.stdout + r.stderr).strip()[-160:]}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
