#!/usr/bin/env python3
"""A comparison's 0 or 1 is an operand of arithmetic.  Ledger CG-acc-condarith.

CG-acc-condbit let `|`, `&` and `^` take a comparison's 0 or 1 as an operand.  Any other word
operation on one -- `+`, `-`, `*`, `/`, `%` or a shift -- was refused, and the whole function
went to the stack generator: `(a > b) + (a != b)` at PC_ADI, `(a != b) * 2` at PC_MPI, a count
of matches `n = n + (x == k)`.  Now, outside --shape=mpw, a comparison (a word compare, a long
against zero, or two longs compared) is an operand of every word operation.

Checks:
  - --gen=acc: r1 to r8 are the accumulator generator's;
  - --shape=mpw: r1 is still the stack generator's;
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

FUNCS = """int r1(int a, int b) { return (a > b) + (a != b); }
int r2(int a, int b) { return (a != b) * 2; }
int r3(int a, int b) { return 5 - (a < b); }
int r4(long a, long b) { return (a > b) + (a != b); }
int r5(int a) { return (a == 3) << 4; }
int r6(unsigned a, unsigned b) { return 7 * (a >= b) + (a == b) * (a + 1); }
int r7(int a, int b) { return 100 / ((a != b) + 1) + (a > b) % 2; }
int r8(int *v, int n, int k) { int i, c; c = 0; for (i = 0; i < n; i++) c = c + (v[i] == k); return c; }
"""
CASES = [(1, 2), (2, 1), (3, 3), (-1, 1), (0x7FFF, -0x8000)]
VEC = [3, 1, 3, 3, 0, -3]


def model():
    out = []
    for a, b in CASES:
        ua, ub = a & 0xFFFF, b & 0xFFFF
        out += [int(a > b) + int(a != b), int(a != b) * 2, 5 - int(a < b),
                int(a > b) + int(a != b), int(a == 3) << 4,
                (7 * int(ua >= ub) + int(ua == ub) * ((ua + 1) & 0xFFFF)) & 0xFFFF,
                100 // (int(a != b) + 1) + int(a > b) % 2]
    out += [sum(1 for v in VEC if v == k) for k in (3, 0, 7)]
    return out


def val_src():
    lines = ["int V[6] = {%s};" % ", ".join(str(v) for v in VEC), "void main(void) {",
             "    unsigned long *o = (unsigned long *)0x14000;"]
    k = 0
    for a, b in CASES:
        for call in (f"r1({a}, {b})", f"r2({a}, {b})", f"r3({a}, {b})", f"r4({a}L, {b}L)",
                     f"r5({a})", f"r6({a & 0xFFFF}u, {b & 0xFFFF}u)", f"r7({a}, {b})"):
            lines.append(f"    o[{k}] = (unsigned long)(long){call};")
            k += 1
    for kk in (3, 0, 7):
        lines.append(f"    o[{k}] = (unsigned long)(long)r8(V, 6, {kk});")
        k += 1
    lines += [f"    o[{k}] = 0x1234;", "}"]
    return FUNCS + "\n".join(lines) + "\n", k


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
        for name in ("r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8"):
            m = re.search(r"--- Function: %s\b[^\n]*\n[^\n]*" % name, t)
            check(f"--gen=acc: {name} is the accumulator generator's",
                  bool(m) and "(accumulator generator)" in m.group(0), m.group(0) if m else "")
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        m = re.search(r"--- Function: r1\b[^\n]*", t)
        check("--shape=mpw: r1 is still the stack generator's",
              bool(m) and "(accumulator generator)" not in m.group(0), m.group(0) if m else "")
    src, k = val_src()
    expect = [v & 0xFFFFFFFF for v in model()] + [0x1234]
    assert len(expect) == k + 1
    case = {"name": "acc_condarith_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": src, "asserts": [(0x14000 + 4 * i, 32, v) for i, v in enumerate(expect)]}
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
