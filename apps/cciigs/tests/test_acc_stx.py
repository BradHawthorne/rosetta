#!/usr/bin/env python3
"""A long stored to a global with STX for the high word.  Ledger CG-acc-stx.

The accumulator generator stored a long in A and X to a global as `PHA / TXA / STA g+2 / PLA /
STA g`: 9 bytes, 21 cycles.  Where the global is addressed absolute, `STX g+2 / STA g` does it in
6 bytes, 10 cycles.  STX has no long form, so a __far global keeps the push, and --shape=mpw
keeps MPW IIGS C's sequence for all.  In the 13 corpus C files at -O2 there were 48 such stores,
none far.

Checks:
  - --gen=acc: sg (a long global stored, negated), sf (a long field of a global stored) and sk (a long
    global stored and its value returned) store the high word with STX and have no PHA / TXA;
  - --gen=acc: sx (a __far long global stored) keeps PHA / TXA / STA >fx+2 / PLA;
  - --shape=mpw: sg keeps PHA / TXA / STA / PLA;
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

FUNCS = """long g;
__far long fx;
struct S { int k; long v; } gs;
void sg(long a) { g = -a; }
void sf(long a) { gs.v = a << 4; }
void sx(long a) { fx = -a; }
long sk(long a) { return g = a - 1; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    gs.k = 0x5A5A;\n"
       "    sg(0x12345678L); o[0] = (unsigned long)g;\n"
       "    sf(0x0ABCDEF1L); o[1] = (unsigned long)gs.v; o[2] = (unsigned long)(long)gs.k;\n"
       "    sx(1L); o[3] = (unsigned long)fx;\n"
       "    o[4] = (unsigned long)sk(0x10000L); o[5] = (unsigned long)g;\n"
       "    o[6] = 0x1234;\n}\n")
EXPECT = [0xEDCBA988, 0xABCDEF10, 0x5A5A, 0xFFFFFFFF, 0xFFFF, 0xFFFF, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(EXPECT)]
failures = 0


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def body(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return [ln.strip() for ln in (m.group(0) if m else "").splitlines()
            if ln.startswith("        ") and ln.split() and not ln.strip().startswith(";")]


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
        for n, hi in (("sg", "g+2"), ("sf", "gs+4"), ("sk", "g+2")):
            b = body(t, n)
            check(f"--gen=acc: {n} stores {hi} with STX, no PHA / TXA",
                  ("STX " + hi) in b and
                  not any(b[i] == "PHA" and b[i + 1] == "TXA" for i in range(len(b) - 1)), b)
        b = body(t, "sx")
        check("--gen=acc: sx (__far) keeps PHA / TXA / STA >fx+2 / PLA",
              "STA >fx+2" in b and "PHA" in b and "PLA" in b
              and not any(x.startswith("STX") for x in b), b)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        b = body(t, "sg")
        check("--shape=mpw: sg keeps PHA / TXA / STA / PLA",
              "PHA" in b and "PLA" in b and not any(x.startswith("STX") for x in b), b)
    case = {"name": "acc_stx_values", "lang": "c", "runtime": True, "load": 0x2000,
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
