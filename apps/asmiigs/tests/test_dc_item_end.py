#!/usr/bin/env python3
"""What may follow an item of an ORCA-form DC.  Ledger ASM-244.

Asm65816 2.1.0 FSntx (DC7-DC8): after an item a comma starts the next item; a
blank, tab or end of line ends the operand (the rest is a comment); anything
else is error #7, Operand Syntax (ORCA/M 2.0 Reference p. 476).  asmiigs skipped
to the next comma and dropped whatever stood there.  ORCA's own M16.Util `str`
macro (`&lab dc i1'L:&string',C'&string'`), expanded where a macro parameter
keeps its quotes (an MPW source; Apple's MPW M16.UTIL `str` writes
`dc.B &string` under STRING PASCAL, so there &string carries its quotes),
became `dc i1'7',C''hello''`: one byte, no text, exit 0.

Checks:
  - ORCA `dc C''hello''` and `dc i1'5',C''hello''`: error, operand syntax;
  - an MPW source using ORCA's str macro: error, not a silent 1-byte string;
  - `dc C'a''b'` is still 61 27 62 (a doubled quote inside a string);
  - `dc i1'1',i1'2' comment` is 2 bytes, rc 0;
  - `dc i1'1' i1'2'` is 1 byte: a blank ends the operand.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def orca(body: str) -> str:
    return "         keep x\nMain     start\n" + body + "         rts\n         end\n"


ORCA_STR = ("         MACRO\n&lab     str   &string\n&lab     dc    i1'L:&string',C'&string'\n"
            "         MEND\n")


def run(a, tmp, name, text):
    src = os.path.join(tmp, name)
    with open(src, "w", newline="\n") as f:
        f.write(text)
    lst = src + ".lst"
    r = subprocess.run([a.asmiigs, src, "-I", tmp, "-o", src + ".o", "-l", lst], cwd=tmp,
                       capture_output=True, text=True)
    out = r.stdout + r.stderr
    code = []
    if os.path.exists(lst):
        for ln in open(lst, errors="replace"):
            parts = ln.split()
            if len(parts) > 2 and len(parts[1]) == 6 and "dc" in ln.lower().split("\t")[-1:][0] if "\t" in ln else False:
                pass
    return r.returncode, out, lst


def dc_bytes(lst: str) -> list[str]:
    got: list[str] = []
    if not os.path.exists(lst):
        return got
    for ln in open(lst, errors="replace"):
        f = ln.rstrip("\n").split()
        if len(f) >= 3 and f[0].isdigit() and len(f[1]) == 6 and " dc " in f" {ln.lower()} ".replace("\t", " "):
            for tok in f[2:]:
                if len(tok) == 2 and all(c in "0123456789ABCDEF" for c in tok):
                    got.append(tok)
                else:
                    break
    return got


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-dcitemend-") as tmp:
        rc, out, _ = run(a, tmp, "o2.asm", orca("         dc    C''hello''\n"))
        check("ORCA dc C''hello'': operand syntax error", rc != 0 and "operand syntax" in out.lower(), out.strip()[:120])
        rc, out, _ = run(a, tmp, "o1.asm", orca("         dc    i1'5',C''hello''\n"))
        check("ORCA dc i1'5',C''hello'': operand syntax error", rc != 0 and "operand syntax" in out.lower())
        with open(os.path.join(tmp, "m16.util"), "w", newline="\n") as f:
            f.write(ORCA_STR)
        rc, out, _ = run(a, tmp, "m.aii", "\tinclude\t'm16.util'\nMain\tPROC\n\tstr\t'hello'\n\trts\n\tENDP\n\tEND\n")
        check("MPW source using ORCA's str macro: an error, not one silent byte",
              rc != 0 and "operand syntax" in out.lower(), out.strip()[:120])
        rc, out, lst = run(a, tmp, "o3.asm", orca("         dc    C'a''b'\n"))
        check("dc C'a''b' is 61 27 62", rc == 0 and dc_bytes(lst) == ["61", "27", "62"], str(dc_bytes(lst)))
        rc, out, lst = run(a, tmp, "o4.asm", orca("         dc    i1'1',i1'2' two bytes\n"))
        check("dc i1'1',i1'2' comment: 2 bytes", rc == 0 and dc_bytes(lst) == ["01", "02"], str(dc_bytes(lst)))
        rc, out, lst = run(a, tmp, "o5.asm", orca("         dc    i1'1' i1'2'\n"))
        check("dc i1'1' i1'2': a blank ends the operand, 1 byte", rc == 0 and dc_bytes(lst) == ["01"], str(dc_bytes(lst)))
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
