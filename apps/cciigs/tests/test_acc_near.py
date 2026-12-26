#!/usr/bin/env python3
"""The accumulator generator in the idealized shape: the unit's own globals absolute.  Ledger CG-acc-near.

Apple's rule (CG-acc-9): MPW IIGS C addressed the data a unit defines far (`LDA >g`), and a global
it only declares absolute.  The accumulator generator followed that rule in every shape.  The
idealized shape's ABI is the stack generator's: every global that is not __far is in the data bank,
addressed absolute, one byte shorter per access.  A long global passed to a call also took
`LDA >g+2 / TAX / LDA >g / PHX / PHA` where `LDA g+2 / PHA / LDA g / PHA` does.

Now, outside --shape=mpw:
  - the unit's own globals are absolute, like the stack generator's (a __far global stays far,
    CG-acc-far);
  - a long global (or a field of one) pushed as an argument is two loads and two pushes.
Under --shape=mpw both stay Apple's.

Checks:
  - --gen=acc: every function from the accumulator generator; no access to the unit's own
    globals is long; a long global argument is `LDA g+2 / PHA / LDA g / PHA`;
  - --shape=mpw: the same globals stay long (Apple's rule);
  - z2 (a CG-acc-pick fixture, where the stack generator won): the accumulator generator's
    object is now no larger than the stack generator's (z1 still is, by its frame: a function
    that uses no direct page, CG-acc-frameless);
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack.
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

FUNCS = """long h1, h2;
int w1;
struct Q { int a; long b; } q;
void g(long a, long b);
void k(int a, long b);
void z2(void) { g(0L, h1); g(0L, h2); }
void z1(void) { g(h1, h2); }
int r1(void) { k(w1, h1); return w1 + 1; }
void qb(void) { k(q.a, q.b); }
long ld(void) { return h1 + q.b; }
void st(long v, int x) { h2 = v; q.a = x; w1 = x + 1; }
void up(void) { w1++; h1 += 5; }
"""
NAMES = ("z2", "z1", "r1", "qb", "ld", "st", "up")
OWN = ("h1", "h2", "w1", "q")

VAL = (FUNCS.replace("void g(long a, long b);\nvoid k(int a, long b);\n", "") +
       "unsigned long *const o = (unsigned long *)0x14000;\nint n;\n"
       "void g(long a, long b) { o[n] = (unsigned long)(a + 2 * b); n++; }\n"
       "void k(int a, long b) { o[n] = (unsigned long)(b - a); n++; }\n")
VAL = ("long h1, h2;\nint w1;\nstruct Q { int a; long b; } q;\n"
       "unsigned long *const o = (unsigned long *)0x14000;\nint n;\n"
       "void g(long a, long b) { o[n] = (unsigned long)(a + 2 * b); n++; }\n"
       "void k(int a, long b) { o[n] = (unsigned long)(b - a); n++; }\n" +
       FUNCS.split("void k(int a, long b);\n", 1)[1] +
       "void main(void) {\n    int t; long u;\n"
       "    n = 0; h1 = 70000L; h2 = -5L; w1 = 9; q.a = 3; q.b = 100000L;\n"
       "    z2(); z1(); t = r1(); o[n] = (unsigned long)t; n++; qb();\n"
       "    u = ld(); o[n] = (unsigned long)u; n++;\n"
       "    st(-123456L, 77); up();\n"
       "    o[n] = (unsigned long)h2; n++; o[n] = (unsigned long)q.a; n++;\n"
       "    o[n] = (unsigned long)w1; n++; o[n] = (unsigned long)h1; n++;\n"
       "    o[n] = 0x1234; n++;\n}\n")
EXPECT = [2 * 70000, 2 * -5, 70000 + 2 * -5, 70000 - 9, 10, 100000 - 3, 70000 + 100000,
          -123456, 77, 79, 70005, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, v in enumerate(EXPECT)]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def long_refs(text):
    return [ln.strip() for n in NAMES for ln in func(text, n).splitlines()
            if re.search(r">(%s)\b" % "|".join(OWN), ln)]


def objsize(cc, asm, td, src, flags):
    c, s, o = (os.path.join(td, x) for x in ("u.c", "u.s", "u.o"))
    open(c, "w", encoding="ascii", newline="\n").write(src)
    if subprocess.run([cc, "-S", "-o", s, c] + flags, capture_output=True).returncode:
        return None
    if subprocess.run([asm, s, "-o", o], capture_output=True).returncode:
        return None
    return os.path.getsize(o)


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc, asm = vh._explicit("--cc"), vh._explicit("--as")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "f.c"), os.path.join(td, "f.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--gen=acc", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        missing = [n for n in NAMES if "(accumulator generator)" not in func(t, n)]
        check("--gen=acc: every function from the accumulator generator", not missing, missing)
        check("--gen=acc: the unit's own globals are absolute", not long_refs(t), long_refs(t))
        body = [ln.split(";")[0].strip() for ln in func(t, "z1").splitlines()]
        want = ["LDA h2+2", "PHA", "LDA h2", "PHA", "LDA h1+2", "PHA", "LDA h1", "PHA"]
        got = [ln for ln in body if ln.startswith(("LDA h", "PHA", "PHX", "TAX"))]
        check("--gen=acc: a long global argument is LDA g+2 / PHA / LDA g / PHA", got == want, got)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        # the scalars are on MPW's near list (~globals, CG-mpw-data); the struct is far
        check("--shape=mpw: the unit's own struct stays long (Apple's rule)",
              sum(">q" in ln for ln in long_refs(t)) >= 5, long_refs(t))
        head = "long h1, h2; int w1; void g(long a, long b);\n"
        # z1 is still a byte larger: its frame (a function that uses no direct page), CG-acc-frameless
        for name, body in (("z2", "void z2(void) { g(0L, h1); g(0L, h2); }"),):
            acc = objsize(cc, asm, td, head + body + "\n", ["--gen=acc"])
            stack = objsize(cc, asm, td, head + body + "\n", ["--gen=stack"])
            check(f"{name}: the accumulator generator's is no larger (acc {acc}, stack {stack})",
                  None not in (acc, stack) and acc <= stack)

    case = {"name": "acc_near_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation", ln))[:1500])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
