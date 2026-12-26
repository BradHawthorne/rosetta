#!/usr/bin/env python3
"""The accumulator generator: a `|` whose right operand is computed holds it on the stack, as MPW
IIGS C did.  Ledger CG-acc-orpush.

Apple's FOLDERPRIV, 15 times (setup_controls' `seeFolders = ((world & 1) << 2) | ((group & 1)
<< 1) | (owner & 1)`, CDEV's `privParms.access.world |= (--ctlValue >> 2) & 0x01`):

    <right> / PHA / <left> / PLX / STX $F6 / ORA $F6

$F6 is the top word of the frame, $FB less the argument bytes less one ($F0 in CDEV, 10 argument
bytes; $F6 in setup_controls, 4).  cciigs held the right operand in a scratch word
(STA $F2 ... ORA $F2).  Under --shape=mpw (the accumulator generator) a word `|` with a computed
right operand now pushes it, evaluates the left and ORs it from that top word.  The evaluation
order is unchanged; other operators are unchanged; the default shape is unchanged.

Checks: the instruction sequence for `|` of three computed terms (two pushes, two
PLX / STX / ORA) and for `c |= <computed>`, with T at $FB - args - 1 for 0 and 2 argument bytes;
values in the simulator in both shapes, including a `|` nested in a `|` operand and calls.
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

FUNCS = """char ca, cb, cc;
int gi;
int id(int v) { return v; }
int three(void) { return ((ca & 1) << 2) | ((cb & 1) << 1) | (cc & 1); }
void setor(int p) { ca |= (p >> 2) & 1; }
int nest(int p) { return (p & 8) | ((p & 1) | ((p >> 1) & 2)); }
int calls(int p) { return id(p & 3) | id(p & 0x30); }
"""
CASES = []
for a, b, c, p in ((0, 0, 0, 0), (1, 0, 1, 5), (-1, -1, -1, 0x3F), (2, 3, 4, 12), (0x7F, 0, 1, 7)):
    st = f"ca = {a}, cb = {b}, cc = {c}, "

    def ch(v):
        v &= 0xFF
        return v - 256 if v & 0x80 else v
    CASES += [(f"({st}three())", ((a & 1) << 2) | ((b & 1) << 1) | (c & 1)),
              (f"({st}setor({p}), ca)", ch(a | ((p >> 2) & 1))),
              (f"({st}nest({p}))", (p & 8) | ((p & 1) | ((p >> 1) & 2))),
              (f"({st}calls({p}))", (p & 3) | (p & 0x30))]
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
        c, s = os.path.join(td, "o.c"), os.path.join(td, "o.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        f = func(t, "three")
        tt = "$%02X" % (0xFB - 0 - 1)
        ok = ("accumulator generator" in f and f.count("PHA") == 2 and
              len(re.findall(r"PLX\s+STX \%s\s+ORA \%s" % (tt, tt), f)) == 2 and
              re.search(r"STA \$[0-9A-F]{2}\s", f.split("JSL")[0] if "JSL" in f else f) is None)
        check(f"three: two PHA, two PLX / STX {tt} / ORA {tt}, no scratch store", ok, f[-900:])
        f = func(t, "setor")
        tt = "$%02X" % (0xFB - 2 - 1)
        check(f"setor (2 argument bytes): PHA / ... / PLX / STX {tt} / ORA {tt}",
              "accumulator generator" in f and "PHA" in f and
              re.search(r"PLX\s+STX \%s\s+ORA \%s" % (tt, tt), f) is not None, f[-700:])

    case = {"name": "acc_orpush_values", "lang": "c", "runtime": True, "load": 0x2000,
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
