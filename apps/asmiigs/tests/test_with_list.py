#!/usr/bin/env python3
"""WITH takes a list of records; a typed import's fields resolve under it.  Ledger ASM-146.

GS.OS/FSTs/AppleShare opens most routines with

        import  mydata:tdata
        with    dp,mydata
        ...
        lda     my_fork_bitmap          ; a tdata field

asmiigs kept only the first WITH name (`dp`), so `my_fork_bitmap` fell through to
tdata's bare template member and assembled as direct page `A5 A0`.  Apple's
APPLESHARE.FST has `AD F5 3E`: an absolute load of mydata+$A0, relocated.  Subs.aii
also writes a bare `import my_fork_bitmap` inside such a WITH, and Apple's code is
again mydata+$A0 (`8E F5 3E`), so the WITH member wins over the import.

Checks, on one PROC:
  - `lda fld` under `with dp,mydata` is absolute (AD 02 00) and its expression
    names mydata (as `lda mydata.fld` does);
  - `lda zz` (a dp field) stays direct page (A5 00);
  - a bare `import fld` does not shadow the WITH member: inside the list both
    `lda fld` expressions name mydata;
  - ENDWITH closes the whole list: after it, `lda fld` is the import (AD 00 00,
    the third and last expression, naming fld);
  - a nested single-name WITH/ENDWITH inside the list leaves the outer list open.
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
    "dp" + T + T + "record" + T + "0", "zz" + T + T + "ds.w" + T + "1", T + T + "endr",
    "tdata" + T + T + "record" + T + "0", "f0" + T + T + "ds.w" + T + "1",
    "fld" + T + T + "ds.w" + T + "1", T + T + "endr",
    "other" + T + T + "record" + T + "0", "oo" + T + T + "ds.w" + T + "1", T + T + "endr",
    "P" + T + T + "PROC",
    T + T + "import" + T + "mydata:tdata",
    T + T + "with" + T + "dp,mydata",
    T + T + "import" + T + "fld",
    T + T + "lda" + T + "fld",
    T + T + "lda" + T + "zz",
    T + T + "with" + T + "other",
    T + T + "lda" + T + "oo",
    T + T + "endwith",
    T + T + "lda" + T + "fld",
    T + T + "endwith",
    T + T + "lda" + T + "fld",
    T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-with-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.o", "-l", "a.lst"], cwd=tmp,
                           capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        lst = open(os.path.join(tmp, "a.lst"), encoding="latin-1").read() \
            if os.path.isfile(os.path.join(tmp, "a.lst")) else ""
        ops = re.findall(r"^\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)\s*\t\tlda\t(\w+)", lst, re.M)
        got = [(name, b.strip()) for b, name in ops]
        print("   ", got)
        d = subprocess.run([a.dumpiigs, os.path.join(tmp, "a.o")], capture_output=True, text=True)
        labels = re.findall(r"PushLabel\s+\(\$83\)\s+label=(\S+)", d.stdout)
        check("under `with dp,mydata`, lda fld is absolute AD 02 00",
              got[:1] == [("fld", "AD 02 00")], str(got[:1]))
        check("its expression names mydata", labels[:1] == ["mydata"], str(labels))
        check("bare `import fld` does not shadow the WITH member",
              labels == ["mydata", "mydata", "fld"], str(labels))
        check("dp field zz stays direct page A5 00", got[1:2] == [("zz", "A5 00")], str(got[1:2]))
        check("nested WITH other: oo is A5 00", got[2:3] == [("oo", "A5 00")], str(got[2:3]))
        check("after the nested ENDWITH the list is still open (AD 02 00)",
              got[3:4] == [("fld", "AD 02 00")], str(got[3:4]))
        check("ENDWITH closes the whole list: fld is the import AD 00 00",
              got[4:5] == [("fld", "AD 00 00")], str(got[4:5]))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
