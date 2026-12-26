#!/usr/bin/env python3
"""EXPORT inside one MPW module claims a name that an earlier module only
defined as a module-local EQU.  Ledger ASM-195.

GSToolbox/PrinterDrivers/IW/HLD.ASM (IW.ASM includes it):

    PrDrvrVer PROC EXPORT              ; line 2252
    PrGetPrinterSpecs
             DefineStack
    ...
    PtrType  Word 0                    ; line 2300: `PtrType equ DummyPC` ($0A)
             sta PtrType,s             ; the stack-frame offset
    startLLD PROC EXPORT               ; line 6622
             lda PtrType               ; line 6768: the buffer below
             Export PtrType            ; line 6804
    PtrType  DS.B 10                   ; line 6805

MPW 3.0 Assembler Reference p. 16: a module's local identifiers are its own and
may be reused in other modules; EXPORT makes this module's definition global.
asmiigs bound `Export PtrType` to the bare spelling, which was PrDrvrVer's EQU,
so the object exported `PtrType` as GEQU $0A and the real label collided with
it (MULTIDEF, value frozen).  Code bytes were already right: each module
resolves the name through its per-PROC alias first.

Checks: no MULTIDEF; Frame's `lda Ptr,s` is A3 0A; Use's `lda Ptr` is
AD 06 00; the object exports Ptr as a GLOBAL at $000006, not a GEQU.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE M65816
         LONGA ON
         LONGI ON
         SEG 'CODE'
Frame    PROC EXPORT
Ptr      EQU 10
         lda Ptr,s
         rtl
         ENDP
Use      PROC EXPORT
         lda Ptr
         Export Ptr
Ptr      DS.B 10
         ENDP
         END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    with tempfile.TemporaryDirectory(prefix="asm195_") as td:
        s, o = os.path.join(td, "u.aii"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(a.asmiigs), s, "-o", o], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if r.returncode or not os.path.exists(o):
            print("FAIL: the fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        code = dict(segment_code(o)).get("CODE", b"")
        d = subprocess.run([os.path.abspath(a.dumpiigs), o], capture_output=True,
                           text=True, timeout=120, errors="replace")
        dump = d.stdout
    fails = []
    if "MULTIDEF" in r.stderr + r.stdout:
        fails.append("MULTIDEF reported for Ptr: " + (r.stderr + r.stdout).strip()[-200:])
    got = code[0:6].hex(" ").upper()
    if got != "A3 0A 6B AD 06 00":
        fails.append("code should be A3 0A 6B AD 06 00 (Frame's EQU, Use's label), got " + got)
    recs = [ln.strip() for ln in dump.splitlines() if re.search(r"\bsym=Ptr\b", ln)]
    if not any(re.search(r"\$E6 GLOBAL .*val=\$000006\b", x) for x in recs):
        fails.append("Ptr should be exported as GLOBAL val=$000006; records: %s" % (recs or "none"))
    if any("GEQU" in x for x in recs):
        fails.append("Ptr exported as a GEQU (Frame's module-local EQU): %s" % recs)
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: EXPORT binds this module's label; the other module's EQU stays local")
    return 0


if __name__ == "__main__":
    sys.exit(main())