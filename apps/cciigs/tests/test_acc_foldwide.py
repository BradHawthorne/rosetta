#!/usr/bin/env python3
"""Long arithmetic on two constants is folded.  Ledger CG-acc-foldwide.

The accumulator generator folded word arithmetic on two constants (acc_fold) but not long
arithmetic.  The front end indexes an array of elements whose size is not a power of two with a
long multiply, `index * size` (PC_MPL), then PC_PXA by 1.  With a constant index the product was
not a constant, so `NB[0]` was not an address.  As the destination waiting under a chained store
(`NB[0].net = NetNum = v;`) it was refused, and the whole function went to the stack generator:
AutoLogon.c's Logon_And_MountVols (`NamesBuffer[0]...`, elements of 13 bytes) in the corpus.
Now PC_MPL, PC_UML, the long shifts and the long bitwise operations on two constants are long
constants, outside --shape=mpw.

Checks:
  - --gen=acc: d4 (NB[0].net = NetNum = v), d5 (NB[1].net = NetNum = v) and k1 (a long
    expression of constants returned) are the accumulator generator's;
  - --gen=acc: k1 loads its value as two immediates, no ~MUL32 call;
  - --shape=mpw: d4 is still left to the stack generator;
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

FUNCS = """struct N { char name[5]; unsigned net; char pad[6]; } NB[4];
unsigned NetNum;
void d4(int v) { NB[0].net = NetNum = v; }
void d5(int v) { NB[1].net = NetNum = v; }
long k1(void) { return (3L * 70000L) ^ (1L << 20) | (0x7FL << 9); }
unsigned long k2(void) { return 0xFFFFFFFFUL * 3UL; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    d4(0x1357); o[0] = (unsigned long)NB[0].net; o[1] = (unsigned long)NetNum;\n"
       "    d5(0x2468); o[2] = (unsigned long)NB[1].net; o[3] = (unsigned long)NetNum;\n"
       "    o[4] = (unsigned long)NB[0].net;\n"
       "    o[5] = (unsigned long)k1(); o[6] = k2();\n"
       "    o[7] = 0x1234;\n}\n")
EXPECT = [0x1357, 0x1357, 0x2468, 0x2468, 0x1357,
          (3 * 70000) ^ (1 << 20) | (0x7F << 9), (0xFFFFFFFF * 3) & 0xFFFFFFFF, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(EXPECT)]
failures = 0


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def body(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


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
        for n in ("d4", "d5", "k1"):
            b = body(t, n)
            check(f"--gen=acc: {n} is the accumulator generator's",
                  "(accumulator generator)" in b.splitlines()[0] if b else False,
                  b.splitlines()[:2])
        b = body(t, "k1")
        check("--gen=acc: k1 is two immediates, no ~MUL32", "~MUL32" not in b and
              re.search(r"LDX #\$[0-9A-F]{4}", b) is not None and
              re.search(r"LDA #\$[0-9A-F]{4}", b) is not None, b[:600])
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        b = body(t, "d4")
        check("--shape=mpw: d4 is still the stack generator's",
              bool(b) and "(accumulator generator)" not in b.splitlines()[0], b.splitlines()[:2])
    case = {"name": "acc_foldwide_values", "lang": "c", "runtime": True, "load": 0x2000,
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
