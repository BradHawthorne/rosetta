#!/usr/bin/env python3
"""A tested word whose code ends in something else's flags is tested in A.  Ledger CG-acc-staleflags.

The accumulator generator branches on a word condition with the flags its last instruction left,
which holds when that instruction loads or computes A.  It tested A again (TAX) only for a call,
whose argument words are dropped with PLY.  Found by the shape fuzz (CG-shape-fuzz, seeds 447
and 718), in every accumulator-generator shape, MPW's included:

  - a long narrowed to its low word, `if ((int)f(...))`, ends as the long's code did: the call's
    PLY, or a runtime long operation's PLA / PLX (`if ((int)(g >> 1))`, `if ((int)(g * h))`), so
    the branch followed the high word or an argument word;
  - a word shifted by 0, or multiplied or divided by 1, emits nothing after its operand.

Now A is tested (TAX) when the code that leaves the word may end that way (acc_flags_stale).

Checks: values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack, each
condition arranged so that the stale flags give the wrong branch.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

SRC = r"""
int gi;
unsigned u;
long g, h;
struct S { int a; long b; } gs;
unsigned long f1(int p0, unsigned long p1) { return (unsigned long)gi; }
long r(long a) { return a; }
unsigned w(unsigned a, long b) { return a; }
unsigned f5(unsigned p0) {
    if ((int)f1((int)p0, (unsigned long)u)) gi = 0; else gi = 9;
    return 3;
}
int c1(void) { if ((int)g) return 1; return 0; }
int c2(void) { if ((int)(g + h)) return 1; return 0; }
int c3(void) { if ((int)r(h)) return 1; return 0; }
int c4(void) { if (w(u, h) << 0) return 1; return 0; }
int c5(void) { if ((unsigned)gs.b) return 1; return 0; }
int c6(void) { if ((int)(g * h)) return 1; return 0; }
int c7(void) { if ((int)(g >> 1)) return 1; return 0; }
int c8(void) { if (w(u, h) * 1) return 1; return 0; }
int c9(void) { return (int)r(h) && 1; }
void main(void) {
    unsigned long *o = (unsigned long *)0x14000;
    gi = -15564; u = 0;
    o[0] = (unsigned long)f5(1);
    o[1] = (unsigned long)gi;
    g = 0x10000L; gs.b = 0x20000L;
    o[2] = (unsigned long)c1();
    o[3] = (unsigned long)c5();
    g = 0x10005L; h = 0x10000L;
    o[4] = (unsigned long)c2();
    g = 0x10003L;
    o[5] = (unsigned long)c6();
    g = 0x10004L;
    o[6] = (unsigned long)c7();
    h = 0x00005L;
    o[7] = (unsigned long)c3();
    o[8] = (unsigned long)c9();
    u = 3; h = 0L;
    o[9] = (unsigned long)c4();
    o[10] = (unsigned long)c8();
    o[11] = 0x1234;
}
"""
#         f5 gi  c1 c5 c2 c6 c7 c3 c9 c4 c8
EXPECT = [3, 0, 0, 0, 1, 0, 1, 1, 1, 1, 1, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(EXPECT)]


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    failures = 0
    case = {"name": "acc_staleflags_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": SRC, "asserts": ASSERTS}
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        failures += not ok
        print(f"  {'PASS' if ok else 'FAIL'}  values, {label}" + ("" if ok else "   " + "\n".join(
            ln for ln in log.splitlines() if re.search(r"MISMATCH|REFUSED|violation|FAULT", ln))[:1500]))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
