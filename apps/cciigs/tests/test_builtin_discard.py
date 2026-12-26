#!/usr/bin/env python3
"""A string/memory built-in called as a statement without a declaration leaves nothing on the stack.
Ledger CC-builtin-discard.

cciigs lowers memcpy, memset, strcpy, malloc, strcmp and strlen to its runtime (~memcpy32 ...)
whether or not the function is declared.  The lowered call leaves its result (a pointer, 4 bytes,
or a word).  An expression statement pops what its expression leaves, but for a call it took the
size from the callee's declared type, and with no declaration it popped nothing: every such
statement left its result on the stack until the function returned.  Apple's FolderPriv.c does
this (`memcpy(pathname, dataPfx, dataPfx->length + 2);` with no declaration in scope), twice in
getPath.

Checks:
  - in the p-code of a function that calls each built-in as a statement, undeclared, every such
    call is followed by a pop of the result's size;
  - with a declaration of another return type (`int memcpy();`) the pop is still the 4 bytes the
    lowered call leaves;
  - by value in the simulator: a loop of 3000 undeclared memcpy statements copies correctly and
    the function returns to its caller with the caller's locals intact (12,000 bytes of stack
    were lost before).
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

UNDECLARED = """char a[8], b[8];
void f(void) {
    memcpy(a, b, 8);
    memset(a, 0, 8);
    strcpy(a, b);
    malloc(4);
    strcmp(a, b);
    strlen(a);
}
"""
DECLARED_INT = """int memcpy();
char a[8], b[8];
void f(void) {
    memcpy(a, b, 8);
}
"""
WANT = [("~memcpy32", 4), ("~memset32", 4), ("~strcpy", 4), ("~malloc32", 4), ("~strcmp", 2),
        ("~strlen", 2)]

VAL = """unsigned long *const o = (unsigned long *)0x14000;
char src[4], dst[4];
int many(void) {
    int i;
    for (i = 0; i < 3000; i = i + 1) {
        src[0] = (char)i;
        memcpy(dst, src, 4);
    }
    return dst[0];
}
void main(void) {
    unsigned guard = 0x1234;
    src[1] = 7;
    o[0] = (unsigned)many();
    o[1] = (unsigned)dst[1];
    o[2] = guard;
}
"""
# 2999 = 0x0BB7: (char)0xB7 is -73 as a signed char -> 0xFFB7 as unsigned int.
ASSERTS = [(0x14000, 32, 0xFFB7), (0x14004, 32, 7), (0x14008, 32, 0x1234)]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def pcode(cc, td, name, src):
    c, s = os.path.join(td, name + ".c"), os.path.join(td, name + ".s")
    open(c, "w", encoding="ascii", newline="\n").write(src)
    r = subprocess.run([cc, "-S", "--std=c89", "--dump-ir", "-o", s, c],
                       capture_output=True, text=True)
    ops = []
    for ln in (r.stdout + r.stderr).splitlines():
        m = re.match(r"^;\s+(PC_\w+)\s*(.*)$", ln)
        if m:
            ops.append((m.group(1), m.group(2)))
    return r.returncode, ops, (r.stdout + r.stderr)[-300:]


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        rc, ops, err = pcode(cc, td, "undecl", UNDECLARED)
        check("the undeclared calls compile", rc == 0 and ops, err)
        for name, size in WANT:
            at = next((i for i, (op, arg) in enumerate(ops)
                       if op == "PC_CUP" and arg.split()[:1] == [name]), -1)
            # strlen's word may be widened first; the pop is the next PC_POP before any other call.
            nxt = next(((op, arg) for op, arg in ops[at + 1:at + 3] if op == "PC_POP"), None) \
                if at >= 0 else None
            got = int(re.search(r"q=(\d+)", nxt[1]).group(1)) if nxt else None
            check(f"{name} as a statement is followed by a pop of {size} bytes", got == size,
                  (at, ops[at:at + 3] if at >= 0 else ops[-8:]))
        rc, ops, err = pcode(cc, td, "declint", DECLARED_INT)
        at = next((i for i, (op, arg) in enumerate(ops)
                   if op == "PC_CUP" and arg.split()[:1] == ["~memcpy32"]), -1)
        nxt = ops[at + 1] if 0 <= at < len(ops) - 1 else ("", "")
        check("declared `int memcpy();`: the pop is still the 4 bytes the lowered call leaves",
              rc == 0 and nxt[0] == "PC_POP" and "q=4" in nxt[1], (rc, nxt, err))

    case = {"name": "builtin_discard_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    ok, log = vh.run_case(dict(case), opt="--std=c89")
    if ok is None:
        print(log)
        return 77
    check("3000 undeclared memcpy statements in a loop: values and the caller's locals", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
