#!/usr/bin/env python3
"""A call to a function with no declaration in scope is a direct call (C89).  Ledger CC-implicit-call.

In C89 a call `f(x)` with no declaration of f in scope declares it implicitly as
`extern int f();` (3.3.2.2).  The parser gave the name the type int, and the call lowering,
which chooses a direct call only for a name of function type, took the other branch: it loaded
the *variable* f as a word and called through it,

    LDA SwapInt / PHA / JSL ~CALLIND

which jumps to whatever the first two bytes of the function's code spell.  Apple's LogonCDEV
sources call SwapInt and Pstrcpy this way, 35 times.  The int result of such a call used as a
statement was also never popped.

Checks:
  - in the p-code, each undeclared call is PC_CUP by name with its argument bytes (not PC_CUI),
    and one used as a statement is followed by a pop of 2 bytes;
  - the assembly imports the name once and has `JSL name`, no ~CALLIND;
  - with --std=c99 the call is still an error;
  - by value in the simulator: a function defined later in the file and called before any
    declaration gets its arguments and returns its value; 3000 statement calls in a loop leave
    the caller's locals intact.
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

SRC = """int f(int x) { return Undecl(x, 2L) + 1; }
void g(void) { Other(); Other(); }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
int count;
int use(int a) { return later(a, 100L) + 1; }
void many(void) {
    int i;
    for (i = 0; i < 3000; i = i + 1)
        tick(i);
}
int later(a, b)
int a;
long b;
{
    return a + (int)b;
}
int tick(v)
int v;
{
    count = count + 1;
    return v;
}
void main(void) {
    unsigned guard = 0x1234;
    o[0] = (unsigned)use(5);
    many();
    o[1] = (unsigned)count;
    o[2] = guard;
}
"""
ASSERTS = [(0x14000, 32, 106), (0x14004, 32, 3000), (0x14008, 32, 0x1234)]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "imp.c"), os.path.join(td, "imp.s")
        open(c, "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([cc, "-S", "--std=c89", "--dump-ir", "-o", s, c],
                           capture_output=True, text=True)
        ops = [m.groups() for m in (re.match(r"^;\s+(PC_\w+)\s*(.*)$", ln)
                                    for ln in (r.stdout + r.stderr).splitlines()) if m]
        check("the undeclared calls compile in C89", r.returncode == 0 and ops,
              (r.stdout + r.stderr)[-300:])
        check("Undecl(x, 2L) is PC_CUP Undecl with 6 argument bytes",
              ("PC_CUP", "Undecl (6 bytes)") in ops, [o for o in ops if o[0].startswith("PC_CU")])
        check("no call goes through a pointer", not any(o[0] == "PC_CUI" for o in ops),
              [o for o in ops if o[0].startswith("PC_CU")])
        at = [i for i, o in enumerate(ops) if o == ("PC_CUP", "Other (0 bytes)")]
        check("Other(); as a statement, twice: each is followed by a pop of 2 bytes",
              len(at) == 2 and all(ops[i + 1][0] == "PC_POP" and "q=2" in ops[i + 1][1] for i in at),
              ops[-8:])

        r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c], capture_output=True, text=True)
        text = open(s).read() if r.returncode == 0 and os.path.exists(s) else ""
        lines = [" ".join(ln.split(";")[0].split()) for ln in text.splitlines()]
        check("the assembly calls by name: JSL Undecl, JSL Other, no ~CALLIND",
              "JSL Undecl" in lines and "JSL Other" in lines and "JSL ~CALLIND" not in lines,
              [ln for ln in lines if ln.startswith("JSL")])
        for name in ("Undecl", "Other"):
            n = sum(ln in (f"EXTERN {name}", f"IMPORT {name}") for ln in lines)
            check(f"{name} is imported once", n == 1, [ln for ln in lines if name in ln][:6])

        r = subprocess.run([cc, "-S", "--std=c99", "-o", s, c], capture_output=True, text=True)
        check("with --std=c99 the undeclared call is still an error",
              r.returncode != 0 and "implicit declaration" in (r.stdout + r.stderr),
              (r.stdout + r.stderr)[-200:])

    case = {"name": "implicit_call_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    ok, log = vh.run_case(dict(case), opt="--std=c89")
    if ok is None:
        print(log)
        return 77
    check("a later-defined function called undeclared: arguments, result, 3000 statement calls",
          bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
