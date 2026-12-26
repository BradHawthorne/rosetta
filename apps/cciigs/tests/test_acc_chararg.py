#!/usr/bin/env python3
"""The accumulator code generator: a char argument.  Ledger CG-acc-21.

A cast to char in an argument list (LogonCDEV's `DoLookup(..., (char)MaxSrvrNames,
(char)(2*4), (char)0xff, ...)`, 3 functions) leaves a byte value where the call wants a word.
The stack generator passes it as a word: the low byte, sign-extended for `char` and zero-extended
for `unsigned char`.  The accumulator generator rejected the argument and left the whole function
to the stack generator.

Now:  a constant is folded (`(char)0xff` is PEA $FFFF, `(char)(2*4)` is PEA $0008); any other
value is evaluated into A, widened as the stack generator does (AND #$00FF, then CMP #$0080 /
BCC / ORA #$FF00 for `char`), and pushed.

Checks: the forms as instruction sequences; values in the simulator with --shape=mpw and
without (K&R callees reading their char parameters; constants, globals, locals and expressions
cast to char and unsigned char).
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

FUNCS = """int g;
int kc(c) char c; { return c; }
int ku(c) unsigned char c; { return c; }
int k3(a, b, c) char a; int b; char c; { return a * 100 + b * 10 + c; }
extern int ext();
int c1(void) { return kc((char)0xff); }
int c2(void) { return kc((char)(2*4)); }
int c3(void) { return kc((char)g); }
int c4(void) { return ku((unsigned char)g); }
int c5(int x) { return k3((char)x, x, (char)(x + 1)); }
int c6(int x) { int t; t = x * 3; return kc((char)t) + ku((unsigned char)t); }
int fo(void) { return (3 - 5) * 7 + (6 & 3) + (1 << 4) + (5 ^ 1) + (8 | 1) + (0x7FFF + 2); }
"""
NAMES = ["c1", "c2", "c3", "c4", "c5", "c6", "fo"]


def sc(v):
    v &= 0xFF
    return v - 256 if v >= 128 else v


CASES = [("c1()", -1), ("c2()", 8), ("(g = 0x1FF, c3())", -1), ("(g = 0x17F, c3())", 127),
         ("(g = 0x1FF, c4())", 255), ("(g = 0x180, c4())", 128),
         ("c5(3)", 3 * 100 + 30 + 4), ("c5(127)", 127 * 100 + 1270 + sc(128)),
         ("c6(50)", sc(150) + 150), ("c6(-1)", sc(-3) + 253),
         ("fo()", -14 + 2 + 16 + 4 + 9 + (0x8001 - 0x10000))]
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


def body(text, name, tag=" (accumulator generator)"):
    """The instructions of one function: mnemonic and operand, labels dropped."""
    part = text.split(f"--- Function: {name}{tag}")
    if len(part) < 2:
        return None
    out = []
    for ln in part[1].split("ENDP")[0].splitlines()[1:]:
        ln = ln.split(";")[0]
        if not ln.strip() or "PROC" in ln or ln.split()[0] == "EXPORT":
            continue
        if not ln[0].isspace():                 # a label, perhaps with an instruction
            ln = ln.split(None, 1)[1] if len(ln.split(None, 1)) > 1 else ""
        if ln.strip():
            out.append(" ".join(ln.split()))
    return out


def has_seq(ins, seq):
    """`seq` occurs in order and adjacent; an item ending in '*' matches by prefix."""
    def m(a, b):
        return a.startswith(b[:-1]) if b.endswith("*") else a == b
    return any(all(m(ins[i + k], s) for k, s in enumerate(seq))
               for i in range(len(ins) - len(seq) + 1))


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "ca.c"), os.path.join(td, "ca.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        check("the source compiles with --shape=mpw", r.returncode == 0,
              (r.stdout + r.stderr)[-300:])
        if r.returncode:
            print(f"\n{failures} failure(s)")
            return 1
        text = open(s).read()
        ins = {n: body(text, n) for n in NAMES}
        check("fo: word arithmetic on constants folds to one LDA #",
              ins["fo"] is not None and sum(i.startswith("LDA #") for i in ins["fo"]) == 1 and
              not any(i.split()[0] in ("ADC", "SBC", "ASL", "AND", "ORA", "EOR")
                      for i in ins["fo"][7:-6]), ins["fo"])
        check("the six callers and fo are generated by the accumulator generator",
              all(v is not None for v in ins.values()),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(v is None for v in ins.values()):
            print(f"\n{failures} failure(s)")
            return 1
        check("c1: (char)0xff is PEA $FFFF", has_seq(ins["c1"], ["PEA $FFFF", "JSL kc"]),
              ins["c1"])
        check("c2: (char)(2*4) is PEA $0008", has_seq(ins["c2"], ["PEA $0008", "JSL kc"]),
              ins["c2"])
        check("c3: (char)g is LDA g / AND #$00FF / CMP #$0080 / BCC / ORA #$FF00 / PHA",
              has_seq(ins["c3"], ["LDA g", "AND #$00FF", "CMP #$0080", "BCC*", "ORA #$FF00",
                                  "PHA", "JSL kc"]), ins["c3"])
        check("c4: (unsigned char)g is LDA g / AND #$00FF / PHA",
              has_seq(ins["c4"], ["LDA g", "AND #$00FF", "PHA", "JSL ku"]), ins["c4"])

    case = {"name": "acc_chararg_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "accumulator generator"), (None, "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
