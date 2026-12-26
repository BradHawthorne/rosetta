#!/usr/bin/env python3
"""A struct/union member list may omit the `;` after its LAST member (A4c of the 2026-10-26 blocker register).

Apple's own APW C 1.x Quickdraw.h ends `union FontID { struct {...} fidRec; Long fidLong }`, and the GS/OS Logon
CDEV header ASPDefs.h ends `struct EntityType { ... char ObjName[NameLength] }`: two independent sources that the
period C compiler accepted.  cciigs stopped with "expected ';' after member" and every unit that included them
failed.  The omission is accepted with a warning; a missing `;` BETWEEN members is still an error.

usage: test_struct_last_member_no_semicolon.py --cc PATH
"""
import os
import subprocess
import sys
import tempfile

GOOD = r'''
struct S { int a; long b };
union U { struct { int x; char y; } r; long l };
typedef struct E { int n; char name[8] } E, *EPtr;
int chk1[sizeof(struct S) == 6 ? 1 : -1];
int chk2[sizeof(E) == 10 ? 1 : -1];
int chk3[sizeof(union U) == 4 ? 1 : -1];
'''
BAD = "struct T { int a int b; };\n"


def run(cc, text):
    with tempfile.TemporaryDirectory(prefix="semi_") as tmp:
        src = os.path.join(tmp, "t.c")
        open(src, "w").write(text)
        return subprocess.run([cc, "-S", src, "-o", os.path.join(tmp, "t.s")], capture_output=True, text=True)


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

    r = run(cc, GOOD)
    check(r.returncode == 0 and "error" not in r.stderr, "last member without ';' compiles (struct, union, typedef'd array member)", r.stderr)
    check("missing ';'" in r.stderr and "warning" in r.stderr, "and says so as a warning", r.stderr)
    r = run(cc, BAD)
    check(r.returncode != 0 and "error" in r.stderr, "a missing ';' between members is still an error", r.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
