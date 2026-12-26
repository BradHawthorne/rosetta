#!/usr/bin/env python3
"""Inside a data record its own labels come first.  Ledger ASM-152.

GS.OS/FSTs/AppleShare/Src/Header.aii has two data records with the same
label names:

    cmd_tbl   record entry          sys_tbl   record entry
    first                           first
              dc.w create ...                 dc.w startup ...
    next                            next
    max_cmd   equ  next-first       max_sys   equ  next-first
              endr                            endr

and `cpx #max_cmd+1`.  The bare aliases first/next are redefined by each
record, so on pass 2 max_cmd read sys_tbl's (8); Apple's APPLESHARE.FST has
`cpx #$0067` (max_cmd = $66).

Checks (listing of one file):
  - max_a equ next-first in a 3-word record is 6;
  - max_b in a 1-word record after it is 2;
  - `dc.w next-first` inside the first record is 6 as well;
  - the record's own scope holds only labels it defines: with `import lk:TT`
    elsewhere (TT has a field `ent`), `dc.w ent` inside `lk record` is the
    enclosing PROC's `ent` (A.U.G AppleShareCDEV AutoLogon.aii's `lookup`
    record and StartTools' `entity` buffer).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

T = "\t"
SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "a" + T + T + "record" + T + "entry",
    "first",
    T + T + "dc.w" + T + "1,2,3",
    "next",
    "max_a" + T + T + "equ" + T + "next-first",
    T + T + "dc.w" + T + "next-first",
    T + T + "endr",
    "b" + T + T + "record" + T + "entry",
    "first",
    T + T + "dc.w" + T + "9",
    "next",
    "max_b" + T + T + "equ" + T + "next-first",
    T + T + "endr",
    "P" + T + T + "PROC",
    T + T + "ldx" + T + "#max_a",
    T + T + "ldy" + T + "#max_b",
    T + T + "ENDP",
    # AutoLogon.aii shape: a typed import names the data record with a template
    # whose field `ent` matches a PROC-local label used inside the record.
    "TT" + T + T + "record" + T + "0",
    "a2" + T + T + "ds.w" + T + "1",
    "ent" + T + T + "ds.w" + T + "1",
    T + T + "endr",
    "Q" + T + T + "PROC",
    T + T + "import" + T + "lk:TT",
    T + T + "lda" + T + "lk.ent",
    T + T + "ENDP",
    "R" + T + T + "PROC",
    "lb" + T + T + "ds.b" + T + "4",
    "ent" + T + T + "ds.b" + T + "2",
    "lk" + T + T + "record",
    T + T + "dc.w" + T + "0",
    T + T + "dc.w" + T + "ent",
    T + T + "endr",
    T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-drscope-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.o", "-l", "a.lst"], cwd=tmp,
                           capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        p = os.path.join(tmp, "a.lst")
        lst = open(p, encoding="latin-1").read() if os.path.isfile(p) else ""
        got = {m.group(2): m.group(1).strip()
               for m in re.finditer(r"^\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)\s*\t\t\S+\t(\S+)", lst, re.M)}
        print("   ", got)
        check("ldx #max_a is 6 (A2 06 00)", got.get("#max_a") == "A2 06 00", str(got.get("#max_a")))
        check("ldy #max_b is 2 (A0 02 00)", got.get("#max_b") == "A0 02 00", str(got.get("#max_b")))
        check("dc.w next-first inside record a is 6", got.get("next-first") == "06 00", str(got.get("next-first")))
        check("inside lk, `ent` is R's label (04 00), not the typed view lk.ent",
              got.get("ent") == "04 00", str(got.get("ent")))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
