#!/usr/bin/env python3
"""SETC of MPW's symbol-table functions, and the long names of four string functions.  Ledger ASM-250.

MPW 3.0 Assembler Reference p. 157: a SETC operand (str-expr) is made of quoted
strings, string parameters, string SET variables and string functions, and
"string functions may be combined with other string and integer functions";
p. 145 lists &NEWSYMTBL, &ENTERSYM, &FINDSYM and &DELSYMTBL as SETA (integer)
functions.  So `&s SETC &INTTOSTR(&FINDSYM(...))` is a string expression and
`&s SETC &FINDSYM(...)` is not.  pp. 154, 160, 161, 164: &STRTOINT (or &S2I),
&INTTOSTR (or &I2S; a negative width fills with zeros), &LOWCASE (or &LC) and
&UPCASE (or &UC); &UPCASE "returns str-expr with any lowercase characters ...
converted", so a quoted literal argument gives its text, not its quotes.

Before this entry open-code SETC of a symbol-table function was refused (ASM-249
tool_gap); in a macro body the four long names were left as text
(DC.B '&INTTOSTR(42)'), &STRTOINT read 0, &UC('ab') kept its quotes, and a bare
&FINDSYM in a SETC was taken as its digits.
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


HEAD = "\tCASE ON\n\tMACHINE M65816\n\tLONGA ON\n\tLONGI ON\n"

MAC = HEAD + """\
\tMACRO
\tSTRS
\tLCLC\t&s
\tLCLA\t&n,&t
&s\tSETC\t&INTTOSTR(42)
\tDC.B\t'&s'
&s\tSETC\t&INTTOSTR(42,4,1)
\tDC.B\t'&s'
&s\tSETC\t&INTTOSTR(7,-4)
\tDC.B\t'&s'
&n\tSETA\t&STRTOINT('17')
\tDC.B\t&n
&s\tSETC\t&UPCASE('ab')
\tDC.B\t'&s'
&s\tSETC\t&LOWCASE('AB')
\tDC.B\t'&s'
&s\tSETC\t&UC('cd')
\tDC.B\t'&s'
&t\tSETA\t&NEWSYMTBL
&s\tSETC\t&INTTOSTR(&ENTERSYM(&t,'K','hi',3))
\tDC.B\t'&s'
&s\tSETC\t&INTTOSTR(&FINDSYM(&t,'K'))
\tDC.B\t'&s'
&s\tSETC\t&SYSVALUE
\tDC.B\t'&s'
&s\tSETC\t&CONCAT('f',&I2S(&SYSFLAGS))
\tDC.B\t'&s'
\tMEND
main\tPROC
\tSTRS
\tENDP
\tEND
"""

OPEN = HEAD + """\
\tGBLC\t&s
\tGBLA\t&t
main\tPROC
&s\tSETC\t&INTTOSTR(&NEWSYMTBL)
\tIF &CONCAT(&s,'')='1' THEN
\tlda\t#1
\tELSE
\tlda\t#0
\tENDIF
&t\tSETA\t&NEWSYMTBL
&s\tSETC\t&INTTOSTR(&ENTERSYM(&t,'K',7,0))
\tIF &CONCAT(&s,'')='1' THEN
\tlda\t#2
\tELSE
\tlda\t#0
\tENDIF
&s\tSETC\t&CONCAT('v',&INTTOSTR(&FINDSYM(&t,'K')),&I2S(&SYSVALUE))
\tIF &CONCAT(&s,'')='v17' THEN
\tlda\t#3
\tELSE
\tlda\t#0
\tENDIF
&s\tSETC\t&INTTOSTR(&DELSYMTBL(&t),-3)
\tIF &CONCAT(&s,'')='001' THEN
\tlda\t#4
\tELSE
\tlda\t#0
\tENDIF
\tENDP
\tEND
"""

M = HEAD + "\tMACRO\n\tM1\n\tLCLC\t&s\n\tLCLA\t&t\n{body}\n\tMEND\nmain\tPROC\n\tM1\n\tENDP\n\tEND\n"
REFUSE = {
    "a macro body's `&s SETC &FINDSYM(...)` (an integer function by itself)":
        M.format(body="&t\tSETA\t&NEWSYMTBL\n&s\tSETC\t&FINDSYM(&t,'K')"),
    "a macro body's `&s SETC &DELSYMTBL(...)`":
        M.format(body="&t\tSETA\t&NEWSYMTBL\n&s\tSETC\t&DELSYMTBL(&t)"),
    "open-code `&s SETC &FINDSYM(...)`":
        HEAD + "\tGBLC\t&s\n\tGBLA\t&t\nmain\tPROC\n&t\tSETA\t&NEWSYMTBL\n&s\tSETC\t&FINDSYM(&t,'K')\n\tENDP\n\tEND\n",
    "open-code `&s SETC &NEWSYMTBL`":
        HEAD + "\tGBLC\t&s\nmain\tPROC\n&s\tSETC\t&NEWSYMTBL\n\tENDP\n\tEND\n",
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-setc-") as tmp:
        rc, out, lst = assemble(a.asmiigs, tmp, "mac", MAC)
        check("macro body: rc 0, no message", rc == 0 and not out.strip(), out.strip()[:300])
        call = max(i + 1 for i, ln in enumerate(MAC.splitlines()) if ln == "\tSTRS")
        r = listing_rows(lst, call)
        want = [("&INTTOSTR(42) is '42'", "34 32"),
                ("&INTTOSTR(42,4,1) is '  2A' (p. 160: spaces)", "20 20 32 41"),
                ("&INTTOSTR(7,-4) is '0007' (p. 160: a negative width fills with zeros)", "30 30 30 37"),
                ("&STRTOINT('17') is 17", "11"),
                ("&UPCASE('ab') is 'AB'", "41 42"),
                ("&LOWCASE('AB') is 'ab'", "61 62"),
                ("&UC('cd') is 'CD', not its quotes", "43 44"),
                ("SETC &INTTOSTR(&ENTERSYM(...)) is '1'", "31"),
                ("SETC &INTTOSTR(&FINDSYM(...)) is '1'", "31"),
                ("SETC &SYSVALUE after finding a string value is 'hi'", "68 69"),
                ("SETC &CONCAT('f',&I2S(&SYSFLAGS)) is 'f3'", "66 33")]
        for k, (what, hexs) in enumerate(want):
            check(f"macro body: {what}", r[k:k + 1] == [hexs], " | ".join(r[k:k + 1]))
        check("macro body: no other rows", len(r) == len(want), f"{len(r)} rows")

        rc, out, lst = assemble(a.asmiigs, tmp, "open", OPEN)
        check("open code: rc 0, no message", rc == 0 and not out.strip(), out.strip()[:300])
        lines = OPEN.splitlines()
        for k, what in enumerate(("SETC &INTTOSTR(&NEWSYMTBL) is '1': the table is made once, not twice",
                                  "SETC &INTTOSTR(&ENTERSYM(...)) is '1'",
                                  "SETC &CONCAT('v',&INTTOSTR(&FINDSYM(...)),&I2S(&SYSVALUE)) is 'v17'",
                                  "SETC &INTTOSTR(&DELSYMTBL(...),-3) is '001'")):
            n = [i + 1 for i, ln in enumerate(lines) if ln == f"\tlda\t#{k + 1}"][0]
            got = listing_rows(lst, n)
            check(f"open code: {what}", got == [f"A9 {k + 1:02X} 00"], str(got) + " " + str(listing_rows(lst, n + 2)))

        for i, (what, src) in enumerate(REFUSE.items()):
            rc, out, _ = assemble(a.asmiigs, tmp, f"r{i}", src)
            check(f"refused with an error: {what}", rc != 0 and "error" in out.lower() and "ASM-250" in out,
                  out.strip().splitlines()[0][:160] if out.strip() else f"rc {rc}, no message")
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
