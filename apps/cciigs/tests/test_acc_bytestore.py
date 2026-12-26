#!/usr/bin/env python3
"""The accumulator generator: a value stored into a char needs no sign extension of the chars it
was made from, when only its low byte can depend on theirs.  Ledger CG-acc-bytestore.

Apple's FOLDERPRIV setup_controls sets flag bits in privParms' byte fields:

    LDA >privParms+n / AND #$00FF / ORA #$0001 / SEP #$20 / STA >privParms+n / REP #$20

The store keeps only the low byte, and the low byte of `|`, `&`, `^`, `+` and `-` depends only
on the low bytes of their operands, so MPW IIGS C did not sign-extend the char.  cciigs did
(CMP #$0080 / BCC / ORA #$FF00, 7 bytes).  Now, under a char store, a char widened inside those
operators is loaded zero-extended.  A shift right, a comparison, a call argument, an index or
a store to an int still extends.

Checks: the shape of `gc = gc | 1`, `gc |= 2`, `gc = gc + gd`, and that `gc = gc >> 1` and
`gi = gc | 1` still extend; values in the simulator in both shapes.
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

FUNCS = """char gc, gd;
int gi;
char tab[4] = { 10, 20, 30, 40 };
void sor(void) { gc = gc | 1; }
void sorc(void) { gc |= 2; }
void sadd(void) { gc = gc + gd; }
void sxm(void) { gc = (gc ^ 0x55) & gd; }
void sshr(void) { gc = gc >> 1; }
void sint(void) { gi = gc | 1; }
void sidx(void) { gd = tab[gc & 3] | gc; }
"""
CASES = []
for c, d in ((-1, 3), (-128, -128), (5, 0x7F), (0x7E, -2)):
    def ch(v):
        v &= 0xFF
        return v - 256 if v & 0x80 else v
    CASES += [(f"(gc = {c}, sor(), gc)", ch(c | 1)),
              (f"(gc = {c}, sorc(), gc)", ch(c | 2)),
              (f"(gc = {c}, gd = {d}, sadd(), gc)", ch(c + d)),
              (f"(gc = {c}, gd = {d}, sxm(), gc)", ch((c ^ 0x55) & d)),
              (f"(gc = {c}, sshr(), gc)", ch(c >> 1)),
              (f"(gc = {c}, sint(), gi)", c | 1),
              (f"(gc = {c}, sidx(), gd)", ch([10, 20, 30, 40][c & 3] | c))]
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
        f = func(t, "sor")
        check("sor: LDA gc / AND #$00FF / ORA #$0001 / SEP / STA gc, no sign extension",
              "accumulator generator" in f and "CMP #$0080" not in f and
              re.search(r"LDA gc\s+AND #\$00FF\s+ORA #\$0001\s+SEP #\$20\s+STA gc", f)
              is not None, f[-500:])
        for name in ("sorc", "sadd", "sxm"):
            f = func(t, name)
            check(f"{name}: no sign extension", "accumulator generator" in f and
                  "CMP #$0080" not in f, f[-600:])
        for name in ("sshr", "sint"):
            f = func(t, name)
            check(f"{name}: still sign-extends", "CMP #$0080" in f, f[-600:])

    case = {"name": "acc_bytestore_values", "lang": "c", "runtime": True, "load": 0x2000,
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
