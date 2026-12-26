#!/usr/bin/env python3
"""The accumulator generator: a char masked within its low 7 bits is not sign-extended.  Ledger
CG-acc-bytemask.

Apple's FOLDERPRIV setup_controls tests flag bits of privParms' byte fields:

    LDA >privParms+n / AND #$00FF / AND #$0001          (char) & 1

The mask keeps no bit the sign extension would set, so MPW IIGS C did not extend.  cciigs
extended first (CMP #$0080 / BCC / ORA #$FF00, 7 bytes) and then masked.  Now a plain char
widened and ANDed with a constant that has no bit above bit 6 is loaded zero-extended.  A mask
that reaches bit 7 or above still extends.

Checks: the shape of `gc & 1` and `gc & 0x7F`, and that `gc & 0x180` still extends; values in
the simulator with --shape=mpw and without, for chars -1, -128, 5 and 0x7F.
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

FUNCS = """char gc;
int m1(void) { return gc & 1; }
int m7(void) { return gc & 0x7F; }
int m9(void) { return gc & 0x180; }
int mix(char a, char b) { return (a & 1) | ((b & 1) << 1); }
"""
CASES = []
for v in (-1, -128, 5, 0x7F):
    CASES += [(f"(gc = {v}, m1())", v & 1), (f"(gc = {v}, m7())", v & 0x7F),
              (f"(gc = {v}, m9())", v & 0x180)]
CASES += [("mix(-1, 2)", 1), ("mix(4, -1)", 2), ("mix(-127, -127)", 3)]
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
        c, s = os.path.join(td, "b.c"), os.path.join(td, "b.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        for name, mask in (("m1", "#$0001"), ("m7", "#$007F")):
            f = func(t, name)
            check(f"{name}: LDA gc / AND #$00FF / AND {mask}, no sign extension",
                  "accumulator generator" in f and "CMP #$0080" not in f and
                  re.search(r"LDA gc\s+AND #\$00FF\s+AND " + re.escape(mask), f) is not None,
                  f[-500:])
        f = func(t, "m9")
        check("m9: a mask past bit 6 (#$0180) still sign-extends", "CMP #$0080" in f, f[-500:])
        f = func(t, "mix")
        check("mix: neither parameter byte is sign-extended", "accumulator generator" in f and
              "CMP #$0080" not in f, f[-600:])

    case = {"name": "acc_bytemask_values", "lang": "c", "runtime": True, "load": 0x2000,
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
