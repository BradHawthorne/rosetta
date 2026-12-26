#!/usr/bin/env python3
"""A long sum spilled to a scratch temp stores its low word first.  Ledger CG-acc-sumspill.

CG-acc-sumstore let a long sum, difference or bitwise operation that is only stored write its low
word to the destination before making the high word.  A long the generator spills to a scratch
temp is the same case: a pointer's base made for an access through it (`p[i]`, `buf[i]`), and the
right operand of a sum, a bitwise operation or a long compare that is not simple.  Each was
`op lo / TAY / TXA / op hi / TAX / TYA / STA t / STX t+2`; now `op lo / STA t / TXA / op hi /
STA t+2`, three bytes and six cycles less.  The destination is saved and put back around each
spill, so a store whose value spills a sum keeps its own.  In the 13 corpus C files at -O2, 83
long sums were spilled this way.

Checks:
  - --gen=acc: p1 (p[i], a pointer plus a long), p2 (gbuf[i], an array plus a long) and q5
    (a < (b + c) in a condition) spill their sum low word first and make no long whole in A
    and X; q1 ((a + b) + (c + d)), q2 ((a | b) ^ (c | d)) and q4 (a global = (a + b) +
    (c + d)) spill the right sum low word first; the left is made whole (it is the operand of
    the last operation), and in q1 and q2 so is the returned result;
  - q3 ((a + b) == (c + d) as a value) is checked for its value only: a long compare used as
    a value is not the accumulator generator's, and the function is the stack generator's;
  - --gen=acc: q4 stores the spilled sum to a temp and the whole to g, each low word first;
  - --shape=mpw: p1 keeps TAY / TXA / ... / TAX / TYA;
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack,
    including p3 (d16[i & 0xF]: a long index scaled after it is made, so it cannot store
    itself to the temp; the first build of this unit stored it unscaled).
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
char gbuf[64];
unsigned short d16[16];
unsigned p3(unsigned long i) { return d16[i & 0xF]; }
int p1(char *p, long i) { return p[i]; }
int p2(long i) { return gbuf[i]; }
long q1(long a, long b, long c, long d) { return (a + b) + (c + d); }
long q2(long a, long b, long c, long d) { return (a | b) ^ (c | d); }
int q3(long a, long b, long c, long d) { return (a + b) == (c + d); }
int q5(long a, long b, long c) { if (a < (b + c)) return 1; return 0; }
void q4(long a, long b, long c, long d) { g = (a + b) + (c + d); }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    int k;\n"
       "    for (k = 0; k < 64; k++) gbuf[k] = (char)(k * 3);\n"
       "    for (k = 0; k < 16; k++) d16[k] = (unsigned short)(0x1100 + k * 7);\n"
       "    o[0] = (unsigned long)(long)p1(gbuf + 10, 5L); o[1] = (unsigned long)(long)p2(33L);\n"
       "    o[2] = (unsigned long)q1(0x0000FFFFL, 1L, 0x00010000L, 0x7FFF0000L);\n"
       "    o[3] = (unsigned long)q2(0x0F000000L, 0x000000F0L, 0x00F00000L, 0x0000000FL);\n"
       "    o[4] = (unsigned long)(long)q3(0x00010000L, 0xFFFFL, 0x0001FFFEL, 1L);\n"
       "    o[5] = (unsigned long)(long)q3(1L, 2L, 3L, 4L);\n"
       "    q4(0x00008000L, 0x00008000L, 0x12340000L, 0x00000001L); o[6] = (unsigned long)g;\n"
       "    o[7] = (unsigned long)(long)q5(0x00010000L, 0xFFFFL, 2L);\n"
       "    o[8] = (unsigned long)(long)q5(0x00010001L, 0xFFFFL, 2L);\n"
       "    o[9] = (unsigned long)p3(0x7FFDUL); o[10] = (unsigned long)p3(0x00012345UL);\n"
       "    o[11] = 0x1234;\n}\n")
EXPECT = [45, 99, 0x80010000, 0x0FF000FF, 1, 0, 0x12350001, 1, 0, 0x1100 + 13 * 7, 0x1100 + 5 * 7, 0x1234]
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


def whole(b):
    """How many longs are made whole in A and X: TAY / TXA / op / TAX / TYA."""
    return sum(b[i] == "TAY" and b[i + 1] == "TXA" and b[i + 3] == "TAX" and b[i + 4] == "TYA"
               for i in range(len(b) - 4))


def fused_to(b, dp):
    """Low-word stores, then TXA, a word operation and the high-word store: to the direct page
    (`dp`) or elsewhere."""
    n = 0
    for i in range(len(b) - 3):
        if (b[i].startswith("STA ") and b[i + 1] == "TXA" and
                re.match(r"(ADC|SBC|AND|ORA|EOR) ", b[i + 2]) and b[i + 3].startswith("STA ")):
            n += bool(re.match(r"STA \$[0-9A-F]{2}$", b[i])) == dp
    return n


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
        for n, left in (("p1", 0), ("p2", 0), ("q1", 2), ("q2", 2), ("q4", 1), ("q5", 0)):
            b = body(t, n)
            check(f"--gen=acc: {n} spills its sum low word first, {left} made whole",
                  fused_to(b, True) == 1 and whole(b) == left, b)
        b = body(t, "q4")
        check("--gen=acc: q4 stores the spilled sum to a temp and the whole to g",
              fused_to(b, True) == 1 and fused_to(b, False) == 1
              and "STA g" in b and "STA g+2" in b, b)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        b = body(t, "p1")
        check("--shape=mpw: p1 keeps TAY / TXA / ... / TAX / TYA", whole(b), b)
    case = {"name": "acc_sumspill_values", "lang": "c", "runtime": True, "load": 0x2000,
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
