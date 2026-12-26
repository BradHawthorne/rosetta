#!/usr/bin/env python3
"""Two longs compared, as a value, are the accumulator generator's.  Ledger CG-acc-longval.

The accumulator generator branched on two longs compared (acc_cond_long), but did not take
their 0 or 1 as a value: a word compare or a long against zero only (is_cond_val).  A function
that returned, stored, passed or combined such a comparison went to the stack generator.  Now,
outside --shape=mpw, the comparison is made at the depth its value is needed, from scratch
words that depth up, and branches to the 0 or the 1.

Checks:
  - --gen=acc: e1 ((a + b) == (c + d) returned), e2 (signed <), e3 (unsigned >=), e4 (two
    comparisons combined with ^), e5 (stored to a global) and e6 (passed to a function) are the
    accumulator generator's;
  - --shape=mpw: e1 is still the stack generator's;
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack,
    over values that differ in the low word only, the high word only, the sign, and not at all.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

FUNCS = """int G;
int id(int v) { return v + 10; }
int e1(long a, long b, long c, long d) { return (a + b) == (c + d); }
int e2(long a, long b) { return a < b; }
int e3(unsigned long a, unsigned long b) { return a >= b; }
int e4(long a, long b) { return (a > b) ^ (a != b); }
void e5(long a) { G = a <= -5L; }
int e6(long a, long b) { return id(a != b); }
"""
PAIRS = [(1, 2), (2, 1), (0x10000, 0x20000), (-1, 1), (1, -1), (70000, 70000),
         (-70000, -5), (0x7FFFFFFF, -0x80000000)]


def s32(v):
    return v & 0xFFFFFFFF


def model():
    out = []
    for a, b in PAIRS:
        out += [int(s32(a + b) == s32(b + s32(a + s32(a - b)))), int(a < b), int(s32(a) >= s32(b)),
                int(a > b) ^ int(a != b), int(a != b) + 10]
    for a in (-5, -4, -70000, 3):
        out.append(int(a <= -5))
    return out


def val_src():
    lines = ["void main(void) {", "    unsigned long *o = (unsigned long *)0x14000;"]
    k = 0
    for a, b in PAIRS:
        la, lb = f"{a}L", f"{b}L"
        if a == -0x80000000:
            la = "(-2147483647L - 1)"
        if b == -0x80000000:
            lb = "(-2147483647L - 1)"
        for call in (f"e1({la}, {lb}, {lb}, {la} + ({la} - {lb}))", f"e2({la}, {lb})",
                     f"e3((unsigned long)({la}), (unsigned long)({lb}))",
                     f"e4({la}, {lb})", f"e6({la}, {lb})"):
            lines.append(f"    o[{k}] = (unsigned long)(long){call};")
            k += 1
    for a in (-5, -4, -70000, 3):
        lines.append(f"    e5({a}L); o[{k}] = (unsigned long)(long)G;")
        k += 1
    lines.append(f"    o[{k}] = 0x1234;")
    lines.append("}")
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
        for name in ("e1", "e2", "e3", "e4", "e5", "e6"):
            m = re.search(r"--- Function: %s\b[^\n]*\n[^\n]*" % name, t)
            check(f"--gen=acc: {name} is the accumulator generator's",
                  bool(m) and "(accumulator generator)" in m.group(0), m.group(0) if m else "")
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        m = re.search(r"--- Function: e1\b[^\n]*", t)
        check("--shape=mpw: e1 is still the stack generator's",
              bool(m) and "(accumulator generator)" not in m.group(0), m.group(0) if m else "")
    src, k = val_src()
    expect = [s32(v) for v in model()] + [0x1234]
    assert len(expect) == k + 1
    case = {"name": "acc_longval_values", "lang": "c", "runtime": True, "load": 0x2000,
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
