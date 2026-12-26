#!/usr/bin/env python3
"""A long sum adds a global operand from where it is.  Ledger CG-acc-sumglobal.

The accumulator generator added two longs in line by evaluating the right one into two scratch
words, then the left, then ADC from the scratch.  Only a long in the direct page was added from
where it is.  So `a * b + h1` (h1 a global) loaded h1 into scratch before the multiply's call and
added it afterwards, and the scratch words cost the function its frame (CG-acc-frameless): at
-O2 the stack generator's m1 was smaller (CG-acc-pick).

Now a long global (or a long field of one) is added and subtracted from where it is: it is put on
the right of a sum, and the other side is evaluated first.  The global is addressed as every other
access to it is (absolute, or long when __far or under --shape=mpw).

Checks:
  - --gen=acc -O2: m1 (a * b + h1), s2 (a * b - h1) and f2 (a * b + fg, fg __far) use no scratch
    word, set no frame (no TCS before the exit), and add or subtract the global from where it is;
  - f2 adds the __far global long (`>fg`);
  - m1 at -O2: the accumulator generator's object is no larger than the stack generator's;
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

FUNCS = """long h1;
__far long fg;
struct S { int k; long v; } gs;
long m1(long a, long b) { return a * b + h1; }
long s2(long a, long b) { return a * b - h1; }
long f2(long a, long b) { return a * b + fg; }
long v2(long a, long b) { return gs.v + a * b; }
"""
NAMES = ("m1", "s2", "f2", "v2")
DIRECT = {"m1": r"ADC (h1\+2|h1)$", "s2": r"SBC (h1\+2|h1)$", "f2": r"ADC >(fg\+2|fg)$",
          "v2": r"ADC (gs\+2|gs\+4)$"}

VAL = (FUNCS + "void main(void) {\n"
       "    unsigned long *o = (unsigned long *)0x14000;\n"
       "    h1 = 100000L; fg = -7L; gs.v = 0x10000L;\n"
       "    o[0] = (unsigned long)m1(300L, 5L);\n"
       "    o[1] = (unsigned long)s2(300L, 5L);\n"
       "    o[2] = (unsigned long)f2(-300L, 5L);\n"
       "    o[3] = (unsigned long)v2(70000L, 2L);\n"
       "    o[4] = 0x1234;\n}\n")
EXPECT = [1500 + 100000, 1500 - 100000, -1500 - 7, 0x10000 + 140000, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, v in enumerate(EXPECT)]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def body(text, name):
    return [ln.strip() for ln in func(text, name).splitlines()
            if ln.startswith("        ") and ln.split() and not ln.strip().startswith(";")]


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
        r = subprocess.run([cc, "-S", "-O2", "--gen=acc", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        for n in NAMES:
            b = body(t, n)
            check(f"--gen=acc -O2: {n} from the accumulator generator",
                  "(accumulator generator)" in func(t, n))
            direct = [ln for ln in b if re.search(DIRECT[n], ln)]
            check(f"--gen=acc -O2: {n} takes the global from where it is", len(direct) == 2, b)
            check(f"--gen=acc -O2: {n} sets no frame", "TCS" not in b, b)
        head = "long h1;\nlong m1(long a, long b) { return a * b + h1; }\n"
        acc = objsize(cc, asm, td, head, ["-O2", "--gen=acc"])
        stack = objsize(cc, asm, td, head, ["-O2", "--gen=stack"])
        check(f"m1 -O2: the accumulator generator's is no larger (acc {acc}, stack {stack})",
              None not in (acc, stack) and acc <= stack)

    case = {"name": "acc_sum_global_values", "lang": "c", "runtime": True, "load": 0x2000,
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
