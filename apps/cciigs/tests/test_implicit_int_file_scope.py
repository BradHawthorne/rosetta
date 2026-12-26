#!/usr/bin/env python3
"""A file-scope declaration with no type specifier is `int` under C89 (A4f of the 2026-10-26 blocker register).

ORCA/C's Parser.pas (DeclarationSpecifiers) defaults a missing type specifier to int, so
    PManagerFound = TRUE;
    count, total = 4;
    table[2] = {1, 2};
declare ints.  Apple's LogonCDEV/AutoLogon.c has exactly that line after a boolean list that ended in `;`.
cciigs accepted the implicit-int form only for a function (`name(...)`) and stopped with "expected declaration".

Checked: the declarations compile; each name is an int (two bytes, the array two ints) with its initial value; a use compiles.

usage: test_implicit_int_file_scope.py --cc PATH
"""
import os
import re
import subprocess
import sys
import tempfile

SRC = r'''
#define TRUE 1
flag = TRUE;
count, total = 4;
table[2] = {7, 9};
untouched;

int use(void) { return flag + total + table[1] + count; }
'''


def main():
    cc = sys.argv[sys.argv.index("--cc") + 1]
    bad = 0

    def check(ok, what, extra=""):
        nonlocal bad
        print(f"{'PASS' if ok else 'FAIL'} {what}")
        if not ok:
            bad += 1
            if extra:
                print(extra)

    with tempfile.TemporaryDirectory(prefix="implint_") as tmp:
        src = os.path.join(tmp, "t.c")
        out = os.path.join(tmp, "t.s")
        open(src, "w").write(SRC)
        r = subprocess.run([cc, "-S", "--std=c89", src, "-o", out], capture_output=True, text=True)
        check(r.returncode == 0 and "error" not in r.stderr, "untyped file-scope declarations compile (C89)", r.stderr)
        if r.returncode != 0:
            return 1
        txt = open(out).read()
        # initialised objects are emitted as DC I2 (what `int g = 5;` gives); uninitialised ones as DS 2
        check(re.search(r"^count\s+DS\s+2\b", txt, re.M) is not None, "count is a two-byte object")
        check(re.search(r"^untouched\s+DS\s+2\b", txt, re.M) is not None, "untouched (`untouched;`) is a two-byte object")
        check(re.search(r"^flag\s+DC I2'1'", txt, re.M) is not None, "flag = TRUE is an int initialised to 1")
        check(re.search(r"^total\s+DC I2'4'", txt, re.M) is not None, "total = 4 (second declarator) is an int initialised to 4")
        check(re.search(r"^table\s+DC I2'7'\n\s+DC I2'9'", txt, re.M) is not None, "table[2] = {7, 9} is two ints")
        # Either generator: `LDA flag` (stack) or `LDA >flag` (accumulator, CG-acc-default).
        check(re.search(r"LDA [>|]?flag\b", txt) is not None, "a use of the names compiles")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())