#!/usr/bin/env python3
"""The accumulator generator in the idealized shape: no frame it does not use.  Ledger CG-acc-frameless.

Every function from the accumulator generator set up MPW's frame: PHD / TSC / SEC / SBC / TCD /
ADC / TCS, at least six bytes of scratch words below the locals, and an exit of TSC / CLC / ADC /
TCS (and TAY / TYA around it for a value) / PLD.  A function with no locals and no scratch words
paid for a frame it never used, and one that does not use the direct page at all also paid for
the direct page.  That is what the stack generator still won functions by (CG-acc-pick: Dialog2's
ZeroRefCons, BlinkControl).

Now, outside --shape=mpw:
  - the frame is the locals and the scratch words the function uses, with no six-byte minimum
    (kept for a function with an asm statement, which may have been written against MPW's frame);
  - an empty frame: the stack pointer is not moved, so neither the prologue's ADC / TCS nor the
    exit's TSC / CLC / ADC / TCS and TAY / TYA are needed;
  - no frame, no parameter used and no asm statement: no direct page either (no PHD / TCD / PLD).
Under --shape=mpw the frame stays MPW's.

Checks:
  - --gen=acc: every function from the accumulator generator; the frameless ones have no
    PHD / TCD / PLD and no TSC; those using only parameters keep PHD / TCD / PLD and have no TCS;
  - --shape=mpw: every function keeps MPW's prologue (ADC / TCS);
  - z1 (CG-acc-pick's fixture the stack generator still won): the accumulator generator's object
    is now no larger;
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack,
    including a pascal function with a value and recursion through frameless functions.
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
void g(long a, long b);
void k(int a, long b);
void z1(void) { g(h1, h2); }
int c7(void) { return 7; }
int gw(void) { return w1 + 1; }
long gl(void) { return h1; }
void bl(long hd) { k(2, hd); k(0, hd); }
int ad(int a, int b) { return a + b; }
pascal int pd(int a, int b) { return a - b; }
int fr(int n) { if (n == 0) return 0; return fr(n - 1) + 2; }
int lc(int a) { int t; t = a * 3; return t + 1; }
"""
NAMES = ("z1", "c7", "gw", "gl", "bl", "ad", "pd", "fr", "lc")
NO_DP = ("z1", "c7", "gw", "gl")
DP_ONLY = ("bl", "ad", "pd", "fr")

VAL = ("long h1, h2;\nint w1;\nunsigned long *const o = (unsigned long *)0x14000;\nint n;\n"
       "void g(long a, long b) { o[n] = (unsigned long)(a + 2 * b); n++; }\n"
       "void k(int a, long b) { o[n] = (unsigned long)(b - a); n++; }\n" +
       FUNCS.split("void k(int a, long b);\n", 1)[1] +
       "void main(void) {\n    int t; long u;\n"
       "    n = 0; h1 = 70000L; h2 = -5L; w1 = 9;\n"
       "    z1(); bl(123456L);\n"
       "    t = c7(); o[n] = (unsigned long)t; n++;\n"
       "    t = gw(); o[n] = (unsigned long)t; n++;\n"
       "    u = gl(); o[n] = (unsigned long)u; n++;\n"
       "    t = ad(40, 2); o[n] = (unsigned long)t; n++;\n"
       "    t = pd(40, 2); o[n] = (unsigned long)t; n++;\n"
       "    t = fr(5); o[n] = (unsigned long)t; n++;\n"
       "    t = lc(5); o[n] = (unsigned long)t; n++;\n"
       "    o[n] = 0x1234; n++;\n}\n")
EXPECT = [70000 + 2 * -5, 123456 - 2, 123456, 7, 10, 70000, 42, 38, 10, 16, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, v in enumerate(EXPECT)]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def ops(text, name):
    return [ln.split()[0] for ln in func(text, name).splitlines()
            if ln.startswith("        ") and ln.split() and not ln.strip().startswith(";")
            and ln.split()[0] not in ("EXPORT", "ENTRY", "ENDP", "IMPORT")]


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
        for n in NO_DP:
            o = ops(t, n)
            bad = [x for x in o if x in ("PHD", "TCD", "PLD", "TSC", "TCS")]
            check(f"--gen=acc: {n} uses no direct page and no frame", not bad, o)
        for n in DP_ONLY:
            o = ops(t, n)
            # (a pascal function's exit drops its arguments after PLD: TSC / ADC / TCS there)
            check(f"--gen=acc: {n} sets the direct page and no frame",
                  "PHD" in o and "TCD" in o and "PLD" in o and "TCS" not in o[:o.index("PLD")], o)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        kept = [n for n in NAMES if ops(t, n)[:7] != ["PHD", "TSC", "SEC", "SBC", "TCD", "ADC", "TCS"]]
        check("--shape=mpw: every function keeps MPW's prologue", not kept, kept)
        head = "long h1, h2; void g(long a, long b);\n"
        acc = objsize(cc, asm, td, head + "void z1(void) { g(h1, h2); }\n", ["--gen=acc"])
        stack = objsize(cc, asm, td, head + "void z1(void) { g(h1, h2); }\n", ["--gen=stack"])
        check(f"z1: the accumulator generator's is no larger (acc {acc}, stack {stack})",
              None not in (acc, stack) and acc <= stack)

    case = {"name": "acc_frameless_values", "lang": "c", "runtime": True, "load": 0x2000,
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
