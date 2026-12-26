#!/usr/bin/env python3
"""A one- or two-word frame with PHA / PLY.  Ledger CG-acc-frameply.

The accumulator generator moved the stack pointer for a frame with arithmetic: `ADC #k / TCS`
after the direct page was set (4 bytes, 5 cycles), and at the exit `TAY / TSC / CLC / ADC #k /
TCS / TYA` (7 bytes, 13 cycles; 5 bytes, 9 cycles with no value to keep).  For the smallest
frames the stack instructions do it in less of both:
  - entry, a one-word frame: `PHA` (1 byte, 4 cycles; what it pushes is the uninitialized local);
  - exit with a value: one or two `PLY` (1-2 bytes, 5-10 cycles), with no TAY / TYA, since the
    value in A and X is not touched;
  - exit with no value: one `PLY` for a one-word frame.
A frame of three words or more, an odd frame, far locals, a pascal function and --shape=mpw keep
the arithmetic.  In the 13 corpus C files at -O2, 11 exits returning a value had a frame of one
or two words.

Checks:
  - --gen=acc: f2 (one word, returns int) enters with PHA and leaves with one PLY, no TCS after
    the body, no TAY;
  - --gen=acc: f4 (two words, returns int) and l4 (two words, returns long) leave with two PLY;
  - --gen=acc: v2 (one word, void) leaves with one PLY;
  - --gen=acc: f6 (three words) keeps TSC / CLC / ADC #$0006 / TCS at the exit;
  - --shape=mpw: f2 keeps ADC / TCS at entry and exit;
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

FUNCS = """int seed;
void take(int *p) { *p = seed; seed += 3; }
void takel(long *p) { *p = 0x12340000L + seed; seed += 5; }
int f2(void) { int v; take(&v); return v; }
int f4(void) { int v, w; take(&v); take(&w); return v * 16 + w; }
long l4(void) { long v; takel(&v); return v; }
int f6(void) { int v, w, u; take(&v); take(&w); take(&u); return v + w + u; }
int last;
void v2(void) { int v; take(&v); last = v; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    seed = 7;\n"
       "    o[0] = (unsigned long)(long)f2(); o[1] = (unsigned long)(long)f4();\n"
       "    o[2] = (unsigned long)l4(); o[3] = (unsigned long)(long)f6();\n"
       "    v2(); o[4] = (unsigned long)(long)last; o[5] = (unsigned long)(long)seed;\n"
       "    o[6] = 0x1234;\n}\n")
# seed 7: f2 -> 7 (seed 10); f4 -> 10*16+13 = 173 (seed 16); l4 -> 0x12340010 (seed 21);
# f6 -> 21+24+27 = 72 (seed 30); v2 -> last 30 (seed 33).
EXPECT = [7, 173, 0x12340010, 72, 30, 33, 0x1234]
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


def tail(b):
    """The instructions after the last JSL (the exit)."""
    i = max((k for k, x in enumerate(b) if x.startswith("JSL")), default=-1)
    return b[i + 1:]


def exit_plys(b):
    """The PLY run just before PLD at the exit."""
    i = b.index("PLD") if "PLD" in b else len(b)
    n = 0
    while i - 1 - n >= 0 and b[i - 1 - n] == "PLY":
        n += 1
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
        b = body(t, "f2")
        check("--gen=acc: f2 enters with PHA after TCD, no ADC / TCS there",
              "TCD" in b and b[b.index("TCD") + 1] == "PHA", b)
        check("--gen=acc: f2 leaves with one PLY, no TAY / TCS",
              exit_plys(b) == 1 and "TAY" not in tail(b) and "TCS" not in tail(b), b)
        for n in ("f4", "l4"):
            b = body(t, n)
            check(f"--gen=acc: {n} leaves with two PLY, no TAY / TCS",
                  exit_plys(b) == 2 and "TAY" not in tail(b) and "TCS" not in tail(b), b)
        b = body(t, "v2")
        check("--gen=acc: v2 (void) leaves with one PLY", exit_plys(b) == 1
              and "TCS" not in tail(b), b)
        b = body(t, "f6")
        check("--gen=acc: f6 (three words) keeps ADC #$0006 / TCS",
              "ADC #$0006" in tail(b) and "TCS" in tail(b), b)
        r = subprocess.run([cc, "-S", "--shape=mpw", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        b = body(t, "f2")
        check("--shape=mpw: f2 keeps ADC / TCS at entry and exit",
              "TCD" in b and b[b.index("TCD") + 1].startswith("ADC #")
              and "TCS" in tail(b), b)
    case = {"name": "acc_frameply_values", "lang": "c", "runtime": True, "load": 0x2000,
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
