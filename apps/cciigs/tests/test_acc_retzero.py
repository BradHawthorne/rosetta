#!/usr/bin/env python3
"""A char function's closing `return 0` is the accumulator generator's.  Ledger CG-acc-retzero.

When every branch of a function returns, the front end still closes it with `return 0`: a word
constant, with no conversion to the function's type.  The accumulator generator takes a returned
value only of the function's width, and a char function's closing `return 0` is a word, so the
whole function went to the stack generator (ASPCalls.c's cFIListSessions in the corpus:
`if (...) return 0; else return parms.field;`, a char function).  The constant 0 is a char
too: it is now taken as one.

Checks:
  - --gen=acc: c1 (if / else, both returning) and c2 (the same, unsigned char) are the
    accumulator generator's;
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

FUNCS = """struct P { int a; char r; unsigned char u; } P1;
char c1(int k) { if (k) return 0; else return P1.r; }
unsigned char c2(int k) { if (k > 2) return 'x'; else return P1.u; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    P1.r = -5; P1.u = 200;\n"
       "    o[0] = (unsigned long)(long)c1(1); o[1] = (unsigned long)(long)c1(0);\n"
       "    o[2] = (unsigned long)c2(3); o[3] = (unsigned long)c2(0);\n"
       "    o[4] = 0x1234;\n}\n")
EXPECT = [0, 0xFFFFFFFB, ord('x'), 200, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(EXPECT)]
failures = 0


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
        c, s = os.path.join(td, "f.c"), os.path.join(td, "f.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--gen=acc", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        for name in ("c1", "c2"):
            m = re.search(r"--- Function: %s\b[^\n]*\n[^\n]*" % name, t)
            check(f"--gen=acc: {name} is the accumulator generator's",
                  bool(m) and "(accumulator generator)" in m.group(0), m.group(0) if m else "")
    case = {"name": "acc_retzero_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation|FAULT", ln))[:1500])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
