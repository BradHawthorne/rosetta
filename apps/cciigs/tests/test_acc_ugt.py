#!/usr/bin/env python3
"""The accumulator generator: an unsigned `>` or `<=` that branches compares its operands in source
order, as MPW IIGS C did.  Ledger CG-acc-ugt.

Apple's FOLDERPRIV setup_controls, `if(seeFolders > 3) { ... }` with seeFolders unsigned:

    LDA $F0 / CMP #$0003 / BEQ else / BCC else

cciigs exchanged the operands of `>` and `<=` to test with one branch (LDA #$0003 / CMP $F0 /
BCS else).  Under --shape=mpw (the accumulator generator) an unsigned word `>` or `<=` that
branches now loads the left operand and compares the right:

    l > r false, l <= r true:   BEQ target / BCC target
    l > r true,  l <= r false:  BEQ skip / BCS target / skip

Its value (0 or 1), signed compares and longs are unchanged.  The default shape is unchanged.

Checks: the shapes of `if (s > 3)`, `if (s <= 3)` and `while (s > 3)`; values in the simulator in
both shapes over 0, 3, 4 and 0xFFFF, with constant and computed right operands.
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

FUNCS = """unsigned s, t;
int gt(void) { int r = 6; if (s > 3) { r = 5; } return r; }
int le(void) { int r = 6; if (s <= 3) { r = 5; } return r; }
int gtx(void) { int r = 6; if (s > t + 1) { r = 5; } return r; }
int lex(void) { int r = 6; if (s <= t + 1) { r = 5; } return r; }
int wgt(void) { int c = 0; while (s > 3) { s = s - 2; c++; } return c; }
int wle(void) { int c = 0; while (s <= 3) { s = s + 2; c++; } return c; }
int val(void) { return (s > 3) + (s <= 3) * 2; }
"""
CASES = []
for sv, tv in ((0, 0), (3, 2), (4, 3), (0xFFFF, 1), (4, 0xFFFF)):
    st = f"s = {sv}, t = {tv}, "
    tp = (tv + 1) & 0xFFFF

    def wg(v):
        c = 0
        while v > 3:
            v -= 2
            c += 1
        return c

    def wl(v):
        c = 0
        while v <= 3:
            v += 2
            c += 1
        return c
    CASES += [(f"({st}gt())", 5 if sv > 3 else 6), (f"({st}le())", 5 if sv <= 3 else 6),
              (f"({st}gtx())", 5 if sv > tp else 6), (f"({st}lex())", 5 if sv <= tp else 6),
              (f"({st}wgt())", wg(sv)), (f"({st}wle())", wl(sv)),
              (f"({st}val())", (1 if sv > 3 else 0) + (2 if sv <= 3 else 0))]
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
        c, s = os.path.join(td, "u.c"), os.path.join(td, "u.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        for name, pat in (
                ("gt", r"LDA s\s+CMP #\$0003\s+BEQ (\S+)\s+BCC \1\b"),
                ("le", r"LDA s\s+CMP #\$0003\s+BEQ (\S+)\s+BCS \S+\s+\1\b"),
                ("wgt", r"LDA s\s+CMP #\$0003\s+BEQ (\S+)\s+BCS \S+\s+\1\b"),
                ("wle", r"LDA s\s+CMP #\$0003\s+BEQ (\S+)\s+BCC \1\b")):
            f = func(t, name)
            check(f"{name}: LDA s / CMP #$0003 / BEQ, then BCC or BCS",
                  "accumulator generator" in f and re.search(pat, f) is not None, f[-600:])
        f = func(t, "gtx")
        check("gtx: LDA s, then CMP with the computed right operand",
              "accumulator generator" in f and re.search(r"LDA s\s+CMP \$", f) is not None,
              f[-600:])

    case = {"name": "acc_ugt_values", "lang": "c", "runtime": True, "load": 0x2000,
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
