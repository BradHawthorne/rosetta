#!/usr/bin/env python3
"""The accumulator generator: an `&` tested as a condition is moved to Y before the branch, as MPW
IIGS C did.  Ledger CG-acc-andtest.

Apple's FOLDERPRIV tests flag bits ten times, `if(privParms.flags & setOwnerName)` and the like:

    LDA >privParms / AND #$0002 / TAY / BEQ else

MPW IIGS C ended the tested `&` with TAY; a plain variable tested branches on its load
(LDA $DA / BEQ).  cciigs branched on the AND.  Under --shape=mpw (the accumulator generator) a
word `&` tested as a condition now ends with TAY; any other value is tested as before.  One byte
more each; the default shape is unchanged.

Checks: `if (x & 2)`, `if (!(x & 1))`, `while (x & 4)` end AND / TAY / branch; `if (x)` and
`if (x | 1)` do not; values in the simulator in both shapes.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

FUNCS = """unsigned x;
int a2(void) { if (x & 2) return 5; return 6; }
int n1(void) { if (!(x & 1)) return 5; return 6; }
int w4(void) { int c = 0; while (x & 4) { x = x + 4; c++; } return c; }
int pl(void) { if (x) return 5; return 6; }
int or1(void) { if (x | 1) return 5; return 6; }
"""
CASES = []
for xv in (0, 1, 2, 3, 4, 0xFFFF):
    st = f"x = {xv}, "

    def w(v):
        c = 0
        while v & 4:
            v = (v + 4) & 0xFFFF
            c += 1
        return c
    CASES += [(f"({st}a2())", 5 if xv & 2 else 6), (f"({st}n1())", 5 if not xv & 1 else 6),
              (f"({st}w4())", w(xv)), (f"({st}pl())", 5 if xv else 6), (f"({st}or1())", 5)]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned guard = 0x1234;\n" +
       "".join(f"    o[{i}] = (unsigned)({c});\n" for i, (c, _) in enumerate(CASES)) +
       f"    o[{len(CASES)}] = guard;\n}}\n")
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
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
        c, s = os.path.join(td, "t.c"), os.path.join(td, "t.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        for name, mask, br in (("a2", "#$0002", "BEQ"), ("n1", "#$0001", "BNE"),
                               ("w4", "#$0004", "BNE")):
            f = func(t, name)
            check(f"{name}: AND {mask} / TAY / {br}", "accumulator generator" in f and
                  re.search(r"AND %s\s+TAY\s+%s " % (re.escape(mask), br), f) is not None,
                  f[-600:])
        for name in ("pl", "or1"):
            f = func(t, name)
            check(f"{name}: no TAY before the branch", "accumulator generator" in f and
                  re.search(r"TAY\s+B(EQ|NE) ", f) is None, f[-600:])

    case = {"name": "acc_andtest_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "MPW shape"), (None, "default shape")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
