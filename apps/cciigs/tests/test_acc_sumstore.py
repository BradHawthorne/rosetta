#!/usr/bin/env python3
"""A stored long sum stores its low word before it computes the high.  Ledger CG-acc-sumstore.

The accumulator generator computed a sum of two longs (or a difference, or a bitwise
operation, with a long or a constant) into A and X and then stored it:
`CLC / ADC lo / TAY / TXA / ADC hi / TAX / TYA / STA d / STX d+2`.  When the sum is only stored,
the low word can go first: `CLC / ADC lo / STA d / TXA / ADC hi / STA d+2`, three bytes and six
cycles less.  The destination is a local, a parameter or a global; through a pointer it is not
(the pointer could point at an operand).  Where the low word's store would write the high
operand word (a union), and under --shape=mpw, the sum is computed whole as before.  In the 13
corpus C files at -O2 about a hundred stored sums had this shape.

Checks:
  - --gen=acc: s1 (a parameter = a + b), s2 (a global = a + b), s3 (a global = a - b) and
    s4 (a global = a + another global), s5 (a global = a ^ b) and s6 (a global = a | a
    constant) have no TAY / TYA or PHA / PLA, store the low word before the high;
  - --gen=acc: u2 (a global union, the low word of the destination over the high word of the
    right operand) keeps TAY / TXA / ... / TAX / TYA.  (With the union on the left its high
    word is in X before the store, and fusing is safe.)  u1, the same with a local union, is
    checked for its value: a local union member is copied to a scratch temp before the sum,
    so its high word is the temp's and the low-word store cannot reach it.
  - --shape=mpw: s2 keeps TAY / TYA;
  - branch on a long immediately after a fused store or in-place increment, including wrap,
    zero and nonzero values in either half;
  - the same for a 32-bit ternary condition (`cpu = dt ? 100u - 1u : 0u;` after
    `dt = a | b`, `dt = a + b` with wrap, or an in-place `dt++`);
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack,
    including a stored sum then read back by the next statement (A must not be taken for it).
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
unsigned long word;
unsigned long local_or(unsigned long a, unsigned long b) {
    unsigned long x;
    x = a | b;
    if (x != 0UL) return 1UL;
    return 0UL;
}
unsigned long global_sum(unsigned long a, unsigned long b) {
    word = a + b;
    if (!word) return 1UL;
    return 0UL;
}
unsigned long inc_test(unsigned long a) {
    a++;
    if (a) return 1UL;
    return 0UL;
}
unsigned long tern_or(unsigned long a, unsigned long b) {
    unsigned long dt;
    unsigned cpu;
    dt = a | b;
    cpu = dt ? 100u - 1u : 0u;
    return cpu;
}
unsigned long tern_sum(unsigned long a, unsigned long b) {
    unsigned long dt;
    unsigned cpu;
    dt = a + b;
    cpu = dt ? 100u - 1u : 0u;
    return cpu;
}
unsigned long tern_inc(unsigned long dt) {
    unsigned cpu;
    dt++;
    cpu = dt ? 100u - 1u : 0u;
    return cpu;
}
union U { long l; struct { int lo; long m; } s; } gu;
void s1(long a, long b, long *o) { a = a + b; *o = a; }
void s2(long a, long b) { g = a + b; }
void s3(long a, long b) { g = a - b; }
void s4(long a) { g = a + h; }
void s5(long a, long b) { g = a ^ b; }
void s6(long a) { g = a | 0x00010001L; }
long u1(long b) { union U u; u.l = 0x00030002L; u.s.m = 0; u.s.m = (b | 1) + u.l; return u.s.m; }
void u2(long b) { gu.s.m = (b | 1) + gu.l; }
long k1(long a, long b) { long t; t = a + b; g = t; return t; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    long w;\n"
       "    s1(0x0001FFFFL, 0x00020001L, &w); o[0] = (unsigned long)w;\n"
       "    s2(0x7FFFFFFFL, 1L); o[1] = (unsigned long)g;\n"
       "    s3(0x00010000L, 1L); o[2] = (unsigned long)g;\n"
       "    h = 0x0000FFFFL; s4(0x00000001L); o[3] = (unsigned long)g;\n"
       "    o[4] = (unsigned long)u1(0x00010000L);\n"
       "    gu.l = 0x00050004L; gu.s.m = 0; gu.l = 0x00050004L; u2(0x00010000L);\n"
       "    o[5] = (unsigned long)gu.s.m;\n"
       "    o[6] = (unsigned long)k1(0x1234FFFFL, 0x00000002L); o[7] = (unsigned long)g;\n"
       "    s5(0x0F0F00FFL, 0x00FF0F0FL); o[8] = (unsigned long)g;\n"
       "    s6(0x10000000L); o[9] = (unsigned long)g;\n"
       "    o[10] = local_or(1UL, 0UL);\n"
       "    o[11] = local_or(0UL, 0x8000UL);\n"
       "    o[12] = local_or(0x10000UL, 0UL);\n"
       "    o[13] = local_or(0UL, 0UL);\n"
       "    o[14] = global_sum(0xFFFFFFFFUL, 1UL);\n"
       "    o[15] = global_sum(1UL, 1UL);\n"
       "    o[16] = inc_test(0UL);\n"
       "    o[17] = inc_test(0xFFFFFFFFUL);\n"
       "    o[18] = tern_or(1UL, 0UL);\n"
       "    o[19] = tern_or(0UL, 0x8000UL);\n"
       "    o[20] = tern_or(0UL, 0x10000UL);\n"
       "    o[21] = tern_or(0UL, 0UL);\n"
       "    o[22] = tern_sum(0xFFFFFFFFUL, 1UL);\n"
       "    o[23] = tern_sum(1UL, 1UL);\n"
       "    o[24] = tern_inc(0UL);\n"
       "    o[25] = tern_inc(0xFFFFFFFFUL);\n"
       "    o[26] = 0x1234;\n}\n")
# u1: u.l = 0x00030002 (words 2, 3); u.s.m = 0 clears words 1-2 -> u.l = 0x00000002;
#     (b | 1) + u.l = 0x00010003 -> stored at words 1-2: m = 0x00010003.
# u2: gu.l = 0x00050004; gu.s.m = 0 clears gu+2..+5 -> gu.l = 0x00000004; reset gu.l = 0x00050004
#     (gu+2 = 5 again, gu+4 = 0); (b | 1) + gu.l = 0x00060005 -> m = 0x00060005.
EXPECT = [0x00040000, 0x80000000, 0x0000FFFF, 0x00010000, 0x00010003, 0x00060005,
          0x12350001, 0x12350001, 0x0FF00FF0, 0x10010001,
          1, 1, 1, 0, 1, 0, 1, 0,
          99, 99, 99, 0, 0, 99, 99, 0, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(EXPECT)]
failures = 0


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def body(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return [ln.strip() for ln in (m.group(0) if m else "").splitlines()
            if ln.startswith("        ") and ln.split() and not ln.strip().startswith(";")
            and not ln.strip().startswith("EXPORT")]


def fused(b):
    """A low-word store, then TXA, an add or subtract, and the high-word store."""
    return any(b[i].startswith("STA ") and b[i + 1] == "TXA" and
               re.match(r"(ADC|SBC|AND|ORA|EOR) ", b[i + 2]) and b[i + 3].startswith("STA ")
               for i in range(len(b) - 3))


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
        for n in ("s1", "s2", "s3", "s4", "s5", "s6"):
            b = body(t, n)
            check(f"--gen=acc: {n} stores the low word first, no TAY / TYA",
                  fused(b) and "TAY" not in b and "TYA" not in b and "PLA" not in b, b)
        b = body(t, "u2")
        check("--gen=acc: u2 (overlap) keeps TAY / TXA / TAX / TYA",
              "TAY" in b and "TYA" in b and not fused(b), b)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        b = body(t, "s2")
        check("--shape=mpw: s2 keeps TAY / TYA", "TAY" in b and "TYA" in b and not fused(b), b)
    case = {"name": "acc_sumstore_values", "lang": "c", "runtime": True, "load": 0x2000,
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
