#!/usr/bin/env python3
"""MPW's symbol-table functions.  Ledger ASM-249.

MPW 3.0 Assembler Reference pp. 154-157, 171: &NEWSYMTBL (a new table's ID,
0 when one cannot be made, up to four at once), &ENTERSYM(tbl, sym, value,
flags) (1 entered, 0 otherwise), &FINDSYM(tbl, sym) (1 found with &SYSVALUE
and &SYSFLAGS set, else 0), &DELSYMTBL(tbl) (1 deleted, 0 otherwise; never the
Assembler's own tables).  &SYSLOCAL and &SYSGLOBAL are the Assembler's local
and global tables, used only as parameters of &ENTERSYM and &FINDSYM;
&SYSLOCAL only inside a code or data module.  p. 16: a definition inside a
code module is local to it.

Before this entry only &FINDSYM(&SYSGLOBAL, ...) was answered (ASM-248), and it
also found a PROC's local EQU; every other table read as 0 without a message.
Checks: the macro's own tables (integer and string values, exact case, the
four-table limit, delete); &SYSLOCAL and &SYSGLOBAL each find their own
symbols only; &ENTERSYM into both Assembler tables defines a usable EQU/SET;
an open-code SETA of &NEWSYMTBL; and every case the manual leaves open is an
error, not an answer.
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


def listing_rows(lst: str, line_no: int) -> list[str]:
    """Every hex row the listing shows for source line `line_no` (macro expansions repeat the call's number)."""
    out = []
    for row in lst.splitlines():
        m = re.match(r"\s*(\d+)\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)", row)
        if m and int(m.group(1)) == line_no:
            out.append(m.group(3).strip())
    return out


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


GOOD = """\
\tMACRO
\tOWN
\tLCLA\t&t,&u,&r,&x
&t\tSETA\t&NEWSYMTBL
&r\tSETA\t&ENTERSYM(&t,'abc',42,7)
&r\tSETA\t&ENTERSYM(&t,'name','hello',3)
&x\tSETA\t&FINDSYM(&t,'abc')
\tdc.w\t&t
\tdc.w\t&r
\tdc.w\t&x
\tdc.w\t&SYSVALUE
\tdc.w\t&SYSFLAGS
&x\tSETA\t&FINDSYM(&t,'ABC')
\tdc.w\t&x
&x\tSETA\t&FINDSYM(&t,'name')
\tdc.b\t'&SYSVALUE'
\tdc.w\t&SYSFLAGS
&u\tSETA\t&NEWSYMTBL
&u\tSETA\t&NEWSYMTBL
&u\tSETA\t&NEWSYMTBL
&u\tSETA\t&NEWSYMTBL
\tdc.w\t&u
&x\tSETA\t&DELSYMTBL(&t)
\tdc.w\t&x
&x\tSETA\t&DELSYMTBL(&t)
\tdc.w\t&x
\tMEND
\tMACRO
\tLOC
\tLCLA\t&x
&x\tSETA\t&FINDSYM(&SYSLOCAL,'LEQ')
\tdc.w\t&x
\tdc.w\t&SYSVALUE
\tdc.w\t&SYSFLAGS
&x\tSETA\t&FINDSYM(&SYSGLOBAL,'LEQ')
\tdc.w\t&x
&x\tSETA\t&FINDSYM(&SYSGLOBAL,'GEQ')
\tdc.w\t&x
\tdc.w\t&SYSVALUE
&x\tSETA\t&FINDSYM(&SYSLOCAL,'GEQ')
\tdc.w\t&x
&x\tSETA\t&FINDSYM(&SYSLOCAL,'HERE')
\tdc.w\t&x
\tdc.w\t&SYSFLAGS
&x\tSETA\t&ENTERSYM(&SYSGLOBAL,'NEWG',9,0)
&x\tSETA\t&ENTERSYM(&SYSLOCAL,'NEWL',11,1)
\tdc.w\t&x
\tMEND
geq\tEQU\t$1234
&t\tSETA\t&NEWSYMTBL
&r\tSETA\t&ENTERSYM(&t,'k',77,2)
\tIF &FINDSYM(&t,'k')=1 AND &SYSVALUE=77 AND &SYSFLAGS=2 THEN
ok1\tEQU\t$61
\tENDIF
main\tPROC
leq\tEQU\t$55
here\tnop
\tOWN
\tLOC
\tlda\t#NEWG
\tlda\t#NEWL
\tlda\t#ok1
\trtl
\tENDP
\tEND
"""


M = "\tMACRO\n\tM1\n\tLCLA\t&x,&t\n{body}\n\tMEND\n"
REFUSE = {
    "&SYSVALUE after a &FINDSYM that found nothing":
        M.format(body="&x\tSETA\t&FINDSYM(&SYSGLOBAL,'NOPE')\n\tdc.w\t&SYSVALUE") + "main\tPROC\n\tM1\n\tENDP\n\tEND\n",
    "&SYSLOCAL outside a code module":
        M.format(body="&x\tSETA\t&FINDSYM(&SYSLOCAL,'NOPE')") + "\tM1\nmain\tPROC\n\trtl\n\tENDP\n\tEND\n",
    "&FINDSYM on a deleted table":
        M.format(body="&t\tSETA\t&NEWSYMTBL\n&x\tSETA\t&DELSYMTBL(&t)\n&x\tSETA\t&FINDSYM(&t,'a')") + "main\tPROC\n\tM1\n\tENDP\n\tEND\n",
    "&ENTERSYM over a code label":
        M.format(body="&x\tSETA\t&ENTERSYM(&SYSLOCAL,'HERE',1,0)") + "main\tPROC\nhere\tnop\n\tM1\n\tENDP\n\tEND\n",
    "&SYSGLOBAL outside a table parameter":
        M.format(body="\tdc.w\t&SYSGLOBAL") + "main\tPROC\n\tM1\n\tENDP\n\tEND\n",
    "an open-code IF with &SYSLOCAL outside a module":
        "\tIF &FINDSYM(&SYSLOCAL,'X')=1 THEN\nxx\tEQU\t1\n\tENDIF\nmain\tPROC\n\trtl\n\tENDP\n\tEND\n",
    "&ENTERSYM of a lower-case name under CASE OFF":
        M.format(body="&x\tSETA\t&ENTERSYM(&SYSGLOBAL,'low',1,0)") + "main\tPROC\n\tM1\n\tENDP\n\tEND\n",
    "&SYSVALUE of a relocatable EQU":
        M.format(body="&x\tSETA\t&FINDSYM(&SYSLOCAL,'REL')\n\tdc.w\t&SYSVALUE") + "main\tPROC\nrel\tEQU\t*\n\tM1\n\tENDP\n\tEND\n",
    "&ENTERSYM flags 2 into an Assembler table":
        M.format(body="&x\tSETA\t&ENTERSYM(&SYSGLOBAL,'ZZ',1,2)") + "main\tPROC\n\tM1\n\tENDP\n\tEND\n",
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-symtbl-") as tmp:
        rc, out, lst = assemble(a.asmiigs, tmp, "good", GOOD)
        check("rc 0, no message", rc == 0 and not out.strip(), out.strip()[:300])
        n_own = max(i + 1 for i, ln in enumerate(GOOD.splitlines()) if ln == "\tOWN")   # the call, not the prototype
        n_loc = n_own + 1
        own = listing_rows(lst, n_own)
        # The ID's number is the assembler's own (p. 154 gives none); only "nonzero" is checked.
        check("own table: a nonzero ID, entered 1, found 1 with &SYSVALUE 42 and &SYSFLAGS 7",
              len(own) >= 5 and own[0] != "00 00" and own[1:5] == ["01 00", "01 00", "2A 00", "07 00"],
              " | ".join(own[:5]))
        check("own table: 'ABC' is not 'abc' (case as entered)", own[5:6] == ["00 00"], " | ".join(own[5:6]))
        check("own table: string value 'hello', flags 3",
              own[6:7] == ["68 65 6C 6C"] and "03 00" in own[7:9], " | ".join(own[6:9]))
        check("four tables at once: the fifth &NEWSYMTBL is 0; delete 1, then 0",
              own[-3:] == ["00 00", "01 00", "00 00"], " | ".join(own[-3:]))
        loc = listing_rows(lst, n_loc)
        check("&SYSLOCAL finds the PROC's EQU: 1, $55, flags 0", loc[0:3] == ["01 00", "55 00", "00 00"], " | ".join(loc[0:3]))
        check("&SYSGLOBAL does not find the PROC's EQU (p. 16)", loc[3:4] == ["00 00"], " | ".join(loc[3:4]))
        check("&SYSGLOBAL finds the file's EQU ($1234)", loc[4:6] == ["01 00", "34 12"], " | ".join(loc[4:6]))
        check("&SYSLOCAL does not find the file's EQU", loc[6:7] == ["00 00"], " | ".join(loc[6:7]))
        check("&SYSLOCAL finds the PROC's label with flags 2", loc[7:9] == ["01 00", "02 00"], " | ".join(loc[7:9]))
        check("&ENTERSYM returned 1", loc[9:10] == ["01 00"], " | ".join(loc[9:10]))
        check("&ENTERSYM into &SYSGLOBAL defines an EQU (lda #NEWG = A9 09 00)", listing_rows(lst, n_loc + 1) == ["A9 09 00"], str(listing_rows(lst, n_loc + 1)))
        check("&ENTERSYM into &SYSLOCAL defines a SET (lda #NEWL = A9 0B 00)", listing_rows(lst, n_loc + 2) == ["A9 0B 00"], str(listing_rows(lst, n_loc + 2)))
        check("open-code SETA &NEWSYMTBL / &ENTERSYM, then &FINDSYM in an IF", listing_rows(lst, n_loc + 3) == ["A9 61 00"], str(listing_rows(lst, n_loc + 3)))

        for i, (what, src) in enumerate(REFUSE.items()):
            rc, out, _ = assemble(a.asmiigs, tmp, f"r{i}", src)
            check(f"refused with an error: {what}", rc != 0 and "error" in out.lower() and "ASM-249" in out,
                  out.strip().splitlines()[0][:160] if out.strip() else f"rc {rc}, no message")
    return finish()


if __name__ == "__main__":
    sys.exit(main())
