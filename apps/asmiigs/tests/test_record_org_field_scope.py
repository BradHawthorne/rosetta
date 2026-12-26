#!/usr/bin/env python3
"""`ORG field` inside a RECORD names that record's own field.  Ledger ASM-132.

GSToolbox/TextEdit: GlobalRecords defines

    TEStyle     RECORD 0
    fontID      ds.l  1
                ORG   fontID
    fontFamily  ds.w  1
    fontAttr    ds.b  1
    fontSize    ds.b  1
    foreColor   ds.w  1  ...

and GlobalVars, later, `TempStyle RECORD WorkArea` (WorkArea = $DC) with the same fields and
the same `ORG fontID`.  Apple's TOOL034 stores `sta TempStyle.fontAttr` as `85 DE` and
`sta TempStyle.foreColor` as `85 E0`.  asmiigs emitted `85 02` and `85 04`: the bare
`fontID` in TempStyle's ORG resolved to TEStyle's fontID (0), so every field after the ORG
lost the $DC base.  It did so only in a file holding a PROC...ENDP (TextEdit's text.aii);
without ENDP the bare name happened to hold the later record's value.  Rebuilt with
mpwmake, these 10 bytes were the whole difference between Tool034 and the shipped file.

Checks (two records sharing field names, each with `ORG f0`, then a PROC...ENDP):
  - the second record's fields after the ORG are based on its own f0 ($DC, $DE, $E0);
  - the first record's are unchanged (0, 2, 4);
  - `ORG f0+2` (an expression naming a field) is based on the record's own f0 too;
  - an ORG to a plain absolute value still works (`ORG 8`).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

RECORDS = (
    "R0\t\tRECORD\t0\n"
    "f0\t\tds.l\t1\n"
    "\t\tORG\tf0\n"
    "f1\t\tds.w\t1\n"
    "f2\t\tds.b\t1\n"
    "f3\t\tds.b\t1\n"
    "f4\t\tds.w\t1\n"
    "\t\tENDR\n"
    "Base\t\tequ\t$DC\n"
    "R1\t\tRECORD\tBase\n"
    "f0\t\tds.l\t1\n"
    "\t\tORG\tf0\n"
    "f1\t\tds.w\t1\n"
    "f2\t\tds.b\t1\n"
    "f3\t\tds.b\t1\n"
    "f4\t\tds.w\t1\n"
    "\t\tENDR\n"
    "R2\t\tRECORD\tBase\n"
    "f0\t\tds.l\t1\n"
    "\t\tORG\tf0+2\n"
    "f1\t\tds.w\t1\n"
    "\t\tENDR\n"
    "R3\t\tRECORD\t$40\n"
    "f0\t\tds.l\t1\n"
    "\t\tORG\t8\n"
    "f1\t\tds.w\t1\n"
    "\t\tENDR\n"
)
REFS = ("R1.f1", "R1.f2", "R1.f4", "R0.f1", "R0.f2", "R0.f4", "R2.f1", "R3.f1")
WANT = (0xDC, 0xDE, 0xE0, 0x00, 0x02, 0x04, 0xDE, 0x08)
SRC = (RECORDS + "\t\tMACHINE\tM65816\nCode\t\tPROC\n"
       + "".join(f"\t\tsta\t{r}\n" for r in REFS)
       + "\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-record-org-") as tmp:
        src = os.path.join(tmp, "r.aii")
        obj = os.path.join(tmp, "r.obj")
        with open(src, "w", encoding="ascii", newline="\n") as f:
            f.write(SRC)
        r = subprocess.run([os.path.abspath(a.asmiigs), src, "-o", obj],
                           capture_output=True, text=True)
        check("the source assembles", r.returncode == 0 and os.path.isfile(obj),
              (r.stderr or r.stdout).strip()[-200:])
        if not os.path.isfile(obj):
            print(f"\n{len(failures)} failure(s)")
            return 1
        data = open(obj, "rb").read()
        # The PROC's bytes are the eight `sta dp` (85 nn) in order, after its name.
        start = data.find(bytes([0x85]), data.find(b"Code"))
        ops = data[start:start + 2 * len(WANT)] if start >= 0 else b""
        check("the code is eight `sta dp`", ops[0::2] == bytes([0x85]) * len(WANT), ops.hex())
        ops = ops[1::2]
        for ref, want, have in zip(REFS, WANT, list(ops) + [None] * len(WANT)):
            check(f"sta {ref} = ${want:02X}", have == want,
                  "" if have == want else f"got {'none' if have is None else f'${have:02X}'}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
