#!/usr/bin/env python3
"""A long global's high word goes straight to X.  Ledger CG-acc-ldx.

The accumulator generator loaded a long global (or a long field of one) as
`LDA g+2 / TAX / LDA g`: the high word through A.  Where the global is addressed absolute, LDX
loads it directly: `LDX g+2 / LDA g`, a byte and two cycles less.  LDX has no long form, so a
__far global keeps `LDA >g+2 / TAX`, and --shape=mpw keeps MPW IIGS C's sequence for all.
In the 13 corpus C files at -O2 there were 111 `LDA abs / TAX / LDA` sequences.

Checks:
  - --gen=acc: rl (a long global returned), rf (a long field returned), ng (a long global
    negated) load the high word with `LDX`, not through A;
  - --gen=acc: rx (a __far long returned) keeps `LDA >fx+2 / TAX`;
  - --shape=mpw: rl keeps `LDA ... / TAX`;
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

FUNCS = """long g, h;
__far long fx;
struct S { int k; long v; } gs;
long rl(void) { return g; }
long rf(void) { return gs.v; }
long rx(void) { return fx; }
long ad(long a) { return (a << 1) + g; }
long ab(long a) { return (a | g) + h; }
long ng(void) { return -g; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    g = 0x12345678L; h = -3L; fx = 0x0BADF00DL; gs.v = 0x7FFF8000L;\n"
       "    o[0] = (unsigned long)rl(); o[1] = (unsigned long)rf(); o[2] = (unsigned long)rx();\n"
       "    o[3] = (unsigned long)ad(0x10000L); o[4] = (unsigned long)ab(0x01000001L);\n"
       "    o[5] = (unsigned long)ng(); o[6] = 0x1234;\n}\n")
EXPECT = [0x12345678, 0x7FFF8000, 0x0BADF00D, (0x20000 + 0x12345678) & 0xFFFFFFFF,
          ((0x01000001 | 0x12345678) - 3) & 0xFFFFFFFF, 0xEDCBA988, 0x1234]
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
        for n, hi in (("rl", "g+2"), ("rf", "gs+4"), ("ng", "g+2")):
            b = body(t, n)
            check(f"--gen=acc: {n} loads {hi} with LDX, not through A",
                  ("LDX " + hi) in b and ("LDA " + hi) not in b, b)
        b = body(t, "rx")
        check("--gen=acc: rx (__far) keeps LDA >fx+2 / TAX",
              "LDA >fx+2" in b and "TAX" in b and not any(x.startswith("LDX") for x in b), b)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        b = body(t, "rl")
        check("--shape=mpw: rl keeps LDA / TAX",
              "TAX" in b and not any(x.startswith("LDX") for x in b), b)
    case = {"name": "acc_ldx_values", "lang": "c", "runtime": True, "load": 0x2000,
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
