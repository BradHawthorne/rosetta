#!/usr/bin/env python3
"""The accumulator code generator: pascal functions and calls to them.  Ledger CG-acc-19.

A `pascal` function takes its arguments left to right (the first deepest) and removes them
itself; its result is in A (and X), as in this compiler's stack generator and ORCA/C without
`#pragma toolparms`.  LogonCDEV's dialog filter procedures are pascal functions (5 of them).

Exit, with `pb` argument bytes (chosen here; Apple's form is not measured: the shipped CDEV's
code resource is compressed):

    TAY / TSC / CLC / ADC #frame / TCS / PLD      ; the frame, as for any function
    LDA 2,S / STA 2+pb,S / LDA 1,S / STA 1+pb,S   ; the return address over the arguments
    TSC / CLC / ADC #pb / TCS / TYA / RTL

Two word moves replace the stack generator's SEP / byte move / REP: the second overwrites one
byte of the first with the same value.  A call pushes the arguments left to right and pulls
nothing after the JSL.

Ledger CC-pascal-ret: the stack generator moved the return address PCL/PCH first and the bank
byte second; with 2 argument bytes the bank's source byte had just been overwritten with PCL, so
a pascal function with one word argument returned to bank PCL.  It now uses the same two word
moves.

Checks: the exit and a call as instruction sequences (and the stack generator's exit for one word
argument); values in the simulator with
--shape=mpw and without (word, long and void pascal functions; nested calls; a C caller's
locals intact; a pascal function calling C and C calling pascal through a pointer).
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
pascal int pf(int a, int b) { return a - b; }
pascal long pl(long a, int b) { return a + b; }
pascal void pv(int *p, int v) { *p = v; }
pascal int pn(void) { return 42; }
pascal int pc(char c, long l, int i) { return c + (int)l + i; }
int cf(int a) { return pf(a, 3) + pf(100, a); }
pascal int pcall(int a) { return cf(a) * 2; }
int nest(void) { return pf(pf(10, 3), pf(4, 9)); }
int viap(int a) { pascal int (*fp)(int, int); fp = pf; return fp(a, 1); }
"""
NAMES = ["pf", "pl", "pv", "pn", "pc", "cf", "pcall", "nest"]

CASES = [("pf(10, 3)", 7), ("pf(3, 10)", -7), ("(unsigned)(pl(0x1FFFFL, 2) >> 16)", 2),
         ("(unsigned)pl(0x1FFFFL, 2)", 1), ("(pv(&g, 77), g)", 77), ("pn()", 42),
         ("pc((char)5, 0x10007L, 20)", 32), ("cf(10)", 7 + 90), ("pcall(10)", 194),
         ("nest()", 7 - (-5)), ("viap(9)", 8)]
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
        c, s = os.path.join(td, "pas.c"), os.path.join(td, "pas.s")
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
        check("the pascal functions and their callers are generated by the accumulator "
              "generator", all(v is not None for v in ins.values()),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(v is None for v in ins.values()):
            print(f"\n{failures} failure(s)")
            return 1
        exit4 = ["PLD", "LDA 2,S", "STA 6,S", "LDA 1,S", "STA 5,S", "TSC", "CLC",
                 "ADC #$0004", "TCS", "TYA", "RTL"]
        check("pf: the exit moves the return address over 4 argument bytes",
              has_seq(ins["pf"], exit4), ins["pf"])
        check("pl: a long result keeps X through the exit",
              has_seq(ins["pl"], ["PLD", "LDA 2,S", "STA 8,S", "LDA 1,S", "STA 7,S", "TSC",
                                  "CLC", "ADC #$0006", "TCS", "TYA", "RTL"]), ins["pl"])
        check("pn: no arguments, the plain exit",
              has_seq(ins["pn"], ["TYA", "PLD", "RTL"]), ins["pn"])
        check("cf: pf(a, 3) pushes left to right and pulls nothing: PEI ($FF) / PEA $0003 / "
              "JSL pf, then no PLY",
              has_seq(ins["cf"], ["PEI ($FF)", "PEA $0003", "JSL pf"]) and
              not any(i == "PLY" for i in ins["cf"]), ins["cf"])

        # Ledger CC-pascal-ret: the stack generator moved PCL/PCH before the bank byte, which
        # with 2 argument bytes overwrote the bank with PCL.
        # Ledger CG-acc-default: the stack generator is --gen=stack now.
        r = subprocess.run([cc, "-S", "--std=c89", "--gen=stack", "-o", s, c],
                           capture_output=True, text=True)
        sg = body(open(s).read(), "pcall", tag=" ---") if r.returncode == 0 else None
        check("stack generator, one word argument: LDA 2,S / STA 4,S / LDA 1,S / STA 3,S",
              sg is not None and has_seq(sg, ["LDA 2,S", "STA 4,S", "LDA 1,S", "STA 3,S",
                                              "TSC", "CLC", "ADC #$0002", "TCS"]), sg)

    case = {"name": "acc_pascal_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "MPW shape"), (None, "default shape"),
                       ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
