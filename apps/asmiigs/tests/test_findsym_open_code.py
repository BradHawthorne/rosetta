#!/usr/bin/env python3
"""&FINDSYM in an open-code IF.  Ledger ASM-248.

MPW 3.0 Assembler Reference p. 156: &FINDSYM(sym-tbl, symbol) returns 0 when
the symbol is not in the table, else 1, and sets &SYSVALUE and &SYSFLAGS
(p. 171: flags 0 for EQU, 1 for SET; the value is the equated value).  The
name keeps its case; under CASE OFF the assembler enters its symbols in upper
case, so `label EQU 1` then &FINDSYM(&SYSGLOBAL,'label') fails and 'LABEL'
succeeds (p. 156).  Apple's AIIGSIncludes E16.GSOS guards its error equates
with `IF &FINDSYM(&SYSGLOBAL,'EOFENCOUNTERED')=0 AND
&FINDSYM(&SYSGLOBAL,'eofencountered')=0 THEN`; asmiigs had no &FINDSYM, the
guard never held, and GSToolbox/ResourceMgr/Resource.a's `lda #eofEncountered`
went external.

Checks: the guarded EQU is defined when the name is new ($4C) and skipped when
it was defined first ($99 kept, no duplicate); lower case misses under CASE OFF;
&SYSVALUE/&SYSFLAGS after an EQU and a SET; CASE ON matches the case as
written; a table other than &SYSGLOBAL is not answered as found.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def listing_bytes(lst: str, line_no: int) -> str:
    """The hex bytes the listing shows for source line `line_no` (first listed row)."""
    for row in lst.splitlines():
        m = re.match(r"\s*(\d+)\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)", row)
        if m and int(m.group(1)) == line_no:
            return m.group(3).strip()
    return ""


def assemble(asm: str, tmp: str, name: str, text: str):
    src = os.path.join(tmp, name + ".aii")
    with open(src, "w", newline="\n") as f:
        f.write(text)
    obj, lst = os.path.join(tmp, name + ".o"), os.path.join(tmp, name + ".lst")
    r = subprocess.run([asm, src, "-o", obj, "-l", lst], cwd=tmp, capture_output=True, text=True)
    listing = open(lst, encoding="latin1").read() if os.path.exists(lst) else ""
    return r.returncode, r.stdout + r.stderr, listing


def finish() -> int:
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


# Line numbers matter: listing_bytes() reads the source line given.
OFF = """\
devNotFound     EQU     $99
    IF &FINDSYM(&SYSGLOBAL,'DEVNOTFOUND')=0 AND &FINDSYM(&SYSGLOBAL,'devnotfound')=0 THEN  ; device not found
devNotFound EQU $10
    ENDIF
    IF &FINDSYM(&SYSGLOBAL,'EOFENCOUNTERED')=0 AND &FINDSYM(&SYSGLOBAL,'eofencountered')=0 THEN  ; end-of-file
eofEncountered EQU $004C
    ENDIF
lab             EQU     7
    IF &FINDSYM(&SYSGLOBAL,'lab')=0 THEN
lowmiss         EQU     $21
    ENDIF
cnt             SET     5
    IF &FINDSYM(&SYSGLOBAL,'LAB')=1 AND &SYSVALUE=7 AND &SYSFLAGS=0 THEN
equok           EQU     $22
    ENDIF
    IF &FINDSYM(&SYSGLOBAL,'CNT')=1 AND &SYSVALUE=5 AND &SYSFLAGS=1 THEN
setok           EQU     $23
    ENDIF
main            PROC
                lda     #eofEncountered
                lda     #devNotFound
                lda     #lowmiss
                lda     #equok
                lda     #setok
                rtl
                ENDP
                END
"""

ON = """\
                CASE    ON
Lab             EQU     1
    IF &FINDSYM(&SYSGLOBAL,'Lab')=1 THEN
asis            EQU     $31
    ENDIF
    IF &FINDSYM(&SYSGLOBAL,'LAB')=0 THEN
upmiss          EQU     $32
    ENDIF
main            PROC
                lda     #asis
                lda     #upmiss
                rtl
                ENDP
                END
"""

LOCAL = """\
Lab             EQU     1
    IF &FINDSYM(&SYSLOCAL,'LAB')=1 THEN
claimed         EQU     $41
    ENDIF
main            PROC
                lda     #claimed
                rtl
                ENDP
                END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-findsym-") as tmp:
        rc, out, lst = assemble(a.asmiigs, tmp, "off", OFF)
        check("CASE OFF: rc 0, nothing external or duplicated",
              rc == 0 and "External reference" not in out and "MULTIDEF" not in out
              and "uplicate" not in out, out.strip()[:300])
        check("a new name: the guarded EQU is defined ($4C)", listing_bytes(lst, 20) == "A9 4C 00", listing_bytes(lst, 20))
        check("a name defined first: the guard skips, $99 stays", listing_bytes(lst, 21) == "A9 99 00", listing_bytes(lst, 21))
        check("CASE OFF: 'lab' is not found", listing_bytes(lst, 22) == "A9 21 00", listing_bytes(lst, 22))
        check("EQU: &SYSVALUE 7, &SYSFLAGS 0", listing_bytes(lst, 23) == "A9 22 00", listing_bytes(lst, 23))
        check("SET: &SYSVALUE 5, &SYSFLAGS 1", listing_bytes(lst, 24) == "A9 23 00", listing_bytes(lst, 24))

        rc, out, lst = assemble(a.asmiigs, tmp, "on", ON)
        check("CASE ON: rc 0, nothing external", rc == 0 and "External reference" not in out, out.strip()[:300])
        check("CASE ON: 'Lab' as written is found", listing_bytes(lst, 10) == "A9 31 00", listing_bytes(lst, 10))
        check("CASE ON: 'LAB' is not found", listing_bytes(lst, 11) == "A9 32 00", listing_bytes(lst, 11))

        rc, out, lst = assemble(a.asmiigs, tmp, "loc", LOCAL)
        check("&SYSLOCAL is not answered as found", listing_bytes(lst, 6) != "A9 41 00", listing_bytes(lst, 6) + " " + out.strip()[:200])
    return finish()


if __name__ == "__main__":
    sys.exit(main())
