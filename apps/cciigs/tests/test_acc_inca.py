#!/usr/bin/env python3
"""Plus or minus 1 or 2 with INC A / DEC A.  Ledger CG-acc-inca.

The accumulator generator added a constant as CLC / ADC #k (4 bytes, 5 cycles) whatever k was.
For a word plus or minus 1 or 2, INC A or DEC A once or twice does it in 1 or 2 bytes, 2 or 4
cycles, with the same N and Z (no word sum leaves its carry for a reader).  A long plus 1 was
CLC / ADC #1 / BCC / INX; INC A / BNE / INX is three bytes and three cycles less, since the low
word carries exactly when it wraps to 0.  --shape=mpw keeps MPW IIGS C's sequences.  In the 13
corpus C files at -O2 there were 38 CLC / ADC #1 and 11 SEC / SBC #1.

Checks:
  - --gen=acc: i1 (a + 1) and i5 (a + 0xFFFF, which is a - 1 for an unsigned) use INC A / DEC A
    and no ADC / SBC #; i3 (a + 2) two INC A; i2 (a - 1) DEC A; i4 (a - 2) two DEC A;
  - --gen=acc: l1 (a long parameter + 1) and l2 (a long global + 1) use INC A / BNE / INX;
  - --gen=acc: l3 (a long - 1) keeps SEC / SBC #1 (no cheaper form);
  - --shape=mpw: i1 keeps CLC / ADC #$0001;
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack,
    across each wrap: 0x7FFF + 1, 0 - 1, 0xFFFF + 1 (long), -1 + 1 (long), a long global
    0x1FFFF + 1, and a branch on a + 1 that is 0.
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
int i1(int a) { return a + 1; }
int i2(int a) { return a - 1; }
int i3(int a) { return a + 2; }
int i4(int a) { return a - 2; }
unsigned i5(unsigned a) { return a + 0xFFFFU; }
long l1(long a) { return a + 1; }
long l2(void) { return g + 1; }
long l3(long a) { return a - 1; }
int c1(int a) { if (a + 1) return 5; return 6; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    g = 0x1FFFFL;\n"
       "    o[0] = (unsigned long)(long)i1(0x7FFF); o[1] = (unsigned long)(long)i2(0);\n"
       "    o[2] = (unsigned long)(long)i3(-1); o[3] = (unsigned long)(long)i4(1);\n"
       "    o[4] = (unsigned long)i5(0U); o[5] = (unsigned long)l1(0xFFFFL);\n"
       "    o[6] = (unsigned long)l1(-1L); o[7] = (unsigned long)l2();\n"
       "    o[8] = (unsigned long)l3(0x10000L); o[9] = (unsigned long)c1(-1);\n"
       "    o[10] = (unsigned long)c1(4); o[11] = 0x1234;\n}\n")
EXPECT = [-0x8000, -1, 1, -1, 0xFFFF, 0x10000, 0, 0x20000, 0xFFFF, 6, 5, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, v in enumerate(EXPECT)]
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
        for n, mn, cnt in (("i1", "INC A", 1), ("i2", "DEC A", 1), ("i3", "INC A", 2),
                           ("i4", "DEC A", 2), ("i5", "DEC A", 1)):
            b = body(t, n)
            check(f"--gen=acc: {n} is {cnt} x {mn}, no ADC/SBC #",
                  b.count(mn) == cnt and
                  not any(re.match(r"(ADC|SBC) #\$(0001|0002|FFFF|FFFE)$", x) for x in b), b)
        for n in ("l1", "l2"):
            b = body(t, n)
            check(f"--gen=acc: {n} is INC A / BNE / INX",
                  "INC A" in b and any(x.startswith("BNE") for x in b) and "INX" in b
                  and "ADC #$0001" not in b, b)
        b = body(t, "l3")
        check("--gen=acc: l3 keeps SEC / SBC #$0001", "SBC #$0001" in b, b)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        b = body(t, "i1")
        check("--shape=mpw: i1 keeps CLC / ADC #$0001", "ADC #$0001" in b and "INC A" not in b, b)
    case = {"name": "acc_inca_values", "lang": "c", "runtime": True, "load": 0x2000,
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
