#!/usr/bin/env python3
"""cciigs keeps the smaller of the two generators' code for each function.  Ledger CG-acc-pick.

Since CG-acc-default, cciigs took the accumulator generator's code for every function it covers.
For some the stack generator's is smaller.  An example is a function that only passes globals
the unit defines to calls: under Apple's rule the accumulator generator addresses those far.

Now (--gen=best, the default) a covered function is generated both ways and the one whose
instructions and data take fewer bytes is kept, the accumulator generator's on a tie.  The other
choices:
  - --gen=acc: the accumulator generator wherever it covers (the old default);
  - --gen=stack: the stack generator only;
  - --shape=mpw: the accumulator generator's code (MPW IIGS C's shape).

Checks, each fixture function in a unit of its own, assembled:
  - the default's object is never larger than --gen=acc's or --gen=stack's, and is the smaller
    of the two;
  - where the stack generator's is smaller than --gen=acc's (the old default), the default keeps
    it, saying so in a comment, and --shape=mpw keeps the accumulator generator's;
  - at least one fixture is such a function, so that path is exercised.  (Which ones are moves as
    the accumulator generator improves: z1 and z2 at first; CG-acc-near took z2, CG-acc-frameless
    z1; t1 at -O2, with an asm statement that may see the frame, now.)  Each fixture is measured at -O0 and -O2.
  - values in the simulator for the default, -O2, --gen=acc and --gen=stack: the picked
    functions call and return correctly (their runtime imports are kept).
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

HEAD = "long h1, h2; int w1; void g(long a, long b); void k(int a, long b);\n"
FUNCS = {
    "z2": "void z2(void) { g(0L, h1); g(0L, h2); }",
    "z1": "void z1(void) { g(h1, h2); }",
    "r1": "int r1(void) { k(w1, h1); return 0; }",
    "b1": "void b1(long hd) { k(2, hd); k(0, hd); }",
    "s1": "int s1(int a, int b) { return a + b; }",
    "m1": "long m1(long a, long b) { return a * b + h1; }",
    # an asm statement that may see the frame (an absolute name: `ldy p`) keeps MPW's frame
    # (CG-acc-frameless, CG-acc-asmframe); at -O2 the stack generator's is smaller
    "t1": "struct T { int a, b, c; long d; int e; };\nint t1(void) {\n"
          "    static struct T p = { 1, 2, 0, 0L, 0 };\n    p.e = 8;\n"
          "    asm {\n        ldy p\n        ldx #p\n        nop\n    }\n    return p.b;\n}",
}

VAL = ("long h1, h2; int w1;\nunsigned long *const o = (unsigned long *)0x14000;\nint n;\n"
       "void g(long a, long b) { o[n] = (unsigned long)(a + 2 * b); n++; }\n"
       "void k(int a, long b) { o[n] = (unsigned long)(b - a); n++; }\n" +
       "\n".join(FUNCS.values()) + "\n"
       "void main(void) {\n    int t;\n    n = 0; h1 = 70000L; h2 = -5L; w1 = 9;\n"
       "    z2(); z1(); t = r1(); o[n] = (unsigned long)t; n++; b1(123456L);\n"
       "    o[n] = (unsigned long)s1(40, 2); n++; o[n] = (unsigned long)m1(-3L, 1000L); n++;\n"
       "    o[n] = 0x1234; n++;\n}\n")
EXPECT = [2 * 70000, 2 * -5, 70000 + 2 * -5, 70000 - 9, 0, 123456 - 2, 123456, 42,
          -3000 + 70000, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, v in enumerate(EXPECT)]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def build(cc, asm, td, src, flags):
    c, s, o = (os.path.join(td, n) for n in ("f.c", "f.s", "f.o"))
    for p in (s, o):
        if os.path.exists(p):
            os.remove(p)
    open(c, "w", encoding="ascii", newline="\n").write(src)
    r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c] + flags, capture_output=True, text=True)
    if r.returncode:
        return None, r.stderr
    text = open(s).read()
    r = subprocess.run([asm, s, "-o", o], capture_output=True, text=True)
    if r.returncode:
        return None, r.stderr
    return os.path.getsize(o), text


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc, asm = vh._explicit("--cc"), vh._explicit("--as")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    wins = []
    with tempfile.TemporaryDirectory() as td:
        for (fname, body), lv in ((f, lv) for f in FUNCS.items() for lv in ([], ["-O2"])):
            src = HEAD + body + "\n"
            name = fname + (" " + lv[0] if lv else "")
            best, tb = build(cc, asm, td, src, lv)
            acc, _ = build(cc, asm, td, src, lv + ["--gen=acc"])
            stack, _ = build(cc, asm, td, src, lv + ["--gen=stack"])
            mpw, tm = build(cc, asm, td, src, lv + ["--shape=mpw"])
            ok = None not in (best, acc, stack) and best == min(acc, stack)
            check(f"{name}: the default is the smaller ({best} of acc {acc}, stack {stack})", ok, tb)
            if ok and stack < acc:
                wins.append(name)
                check(f"{name}: the default keeps it and says why",
                      isinstance(tb, str) and "(accumulator generator)" not in tb and
                      re.search(r"accumulator generator: \d+ bytes, this one \d+", tb) is not None,
                      tb)
                check(f"{name}: --shape=mpw keeps the accumulator generator's",
                      isinstance(tm, str) and "(accumulator generator)" in tm)

    check("a fixture where the stack generator's is smaller (" + ", ".join(wins) + ")", bool(wins))

    case = {"name": "acc_pick_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default (best)"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--gen=stack", "--gen=stack")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines() if "MISMATCH" in ln or "REFUSED" in ln)[:2000])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
