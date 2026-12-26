#!/usr/bin/env python3
"""The accumulator code generator: two longs compared; a field after a variable index.  Ledger CG-acc-14.

Apple's MPW C code compares two longs through a library routine (FOLDERPRIV $0DB4:
JSL $1197 / BNE).  That routine is not reproduced (decisions 11); the comparison is in line here:

  - equal / not equal, the right operand addressed or constant:
        CMP lo / BNE / CPX hi / BEQ or BNE
  - ordered, signed:    CMP lo / TXA / SBC hi / BVS +3 / EOR #$8000 / BMI or BPL
  - ordered, unsigned and pointers:  CMP lo / TXA / SBC hi / BCS or BCC

The front end types a pointer plus a field offset as a word when the pointer is an element
address with a variable index (`tab[i].b`: PC_PXA then PC_ADI of type word).  It is a pointer.

Checks: the forms as instruction sequences; values in the simulator with --shape=mpw and
without; every function but main on the accumulator generator.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """int leq(long a, long b) { if (a == b) return 1; return 2; }
int lne(long a) { if (a != 0x12345L) return 1; return 2; }
int llt(long a, long b) { if (a < b) return 1; return 2; }
int uge(unsigned long a, unsigned long b) { if (a >= b) return 1; return 2; }
int lgt(long a, long b) { if (a > b) return 1; return 2; }
"""

SEQS = [
    ("leq", "a == b: LDX $FB / LDA $F9 / CMP $FD / BNE / CPX $FF / BNE",
     ["LDX $FB", "LDA $F9", "CMP $FD", "BNE*", "CPX $FF", "BNE*"]),
    ("lne", "a != constant: CMP #$2345 / BNE / CPX #$0001 / BEQ",
     ["LDX $FF", "LDA $FD", "CMP #$2345", "BNE*", "CPX #$0001", "BEQ*"]),
    ("llt", "signed a < b: CMP $FD / TXA / SBC $FF / BVS / EOR #$8000 / BMI",
     ["LDX $FB", "LDA $F9", "CMP $FD", "TXA", "SBC $FF", "BVS*", "EOR #$8000", "BMI*"]),
    ("uge", "unsigned a >= b: CMP $FD / TXA / SBC $FF / BCC",
     ["LDX $FB", "LDA $F9", "CMP $FD", "TXA", "SBC $FF", "BCC*"]),
    ("lgt", "signed a > b, the operands exchanged: LDX $FF / LDA $FD / CMP $F9 / TXA / SBC $FB",
     ["LDX $FF", "LDA $FD", "CMP $F9", "TXA", "SBC $FB", "BVS*", "EOR #$8000", "BMI*"]),
]

FUNCS = """unsigned long *const o = (unsigned long *)0x14000;
struct E { int a; long b; char n[5]; };
struct E tab[4];
int leq(long a, long b) { if (a == b) return 1; return 2; }
int lnq(long a, long b) { if (a != b) return 1; return 2; }
int lnc(long a) { if (a != 0x12345L) return 1; return 2; }
int llt(long a, long b) { if (a < b) return 1; return 2; }
int lle(long a, long b) { if (a <= b) return 1; return 2; }
int lgt(long a, long b) { if (a > b) return 1; return 2; }
int lge(long a, long b) { if (a >= b) return 1; return 2; }
int ult(unsigned long a, unsigned long b) { if (a < b) return 1; return 2; }
int uge(unsigned long a, unsigned long b) { if (a >= b) return 1; return 2; }
int pcm(char *p, char *q) { if (p < q) return 1; return 2; }
int neg(long a) { if (a < 0L) return 1; return 2; }
int sum(long a, long b, long c) { if (a + b > c - 1L) return 1; return 2; }
int cnt(void) { long i; int n; n = 0; for (i = 0L; i < 70000L; i = i + 10000L) n++; return n; }
void setf(int i, long v) { tab[i].a = i + 40; tab[i].b = v; }
void setn(int i, int c) { tab[i].n[2] = (char)c; }
long fb(int i) { return tab[i].b; }
int fa(int i) { return tab[i].a; }
int fn(int i) { return tab[i].n[2]; }
"""


def t(c):
    return 1 if c else 2


BIG, SMALL = 0x7FFFFFFF, -0x80000000
CASES = [
    ("leq(5L, 5L)", t(True)), ("leq(0x10005L, 5L)", t(False)), ("leq(5L, 0x10005L)", t(False)),
    ("leq(-1L, -1L)", t(True)), ("leq(0x10005L, 0x10006L)", t(False)),
    ("lnq(7L, 7L)", t(False)), ("lnq(0x20007L, 7L)", t(True)), ("lnq(7L, 8L)", t(True)),
    ("lnc(0x12345L)", t(False)), ("lnc(0x2345L)", t(True)), ("lnc(0x12346L)", t(True)),
    ("llt(-1L, 1L)", t(True)), ("llt(1L, -1L)", t(False)), ("llt(5L, 5L)", t(False)),
    ("llt(0x7FFFFFFFL, -0x7FFFFFFFL - 1L)", t(False)),
    ("llt(-0x7FFFFFFFL - 1L, 0x7FFFFFFFL)", t(True)),
    ("llt(0x10000L, 0xFFFFL)", t(False)), ("llt(0xFFFFL, 0x10000L)", t(True)),
    ("lle(5L, 5L)", t(True)), ("lle(6L, 5L)", t(False)), ("lle(-70000L, 5L)", t(True)),
    ("lgt(5L, 5L)", t(False)), ("lgt(0x10000L, 0xFFFFL)", t(True)), ("lgt(-2L, -1L)", t(False)),
    ("lge(5L, 5L)", t(True)), ("lge(-70000L, -69999L)", t(False)), ("lge(1L, -1L)", t(True)),
    ("ult(0x80000000UL, 1UL)", t(False)), ("ult(1UL, 0x80000000UL)", t(True)),
    ("ult(0x1FFFFUL, 0x20000UL)", t(True)),
    ("uge(0x80000000UL, 1UL)", t(True)), ("uge(3UL, 3UL)", t(True)), ("uge(2UL, 0x10000UL)", t(False)),
    ("pcm((char *)0x1FFFFL, (char *)0x20000L)", t(True)),
    ("pcm((char *)0x810000L, (char *)0x10000L)", t(False)),
    ("neg(-70000L)", t(True)), ("neg(70000L)", t(False)), ("neg(0L)", t(False)),
    ("sum(40000L, 40000L, 80000L)", t(True)), ("sum(40000L, 40000L, 80002L)", t(False)),
    ("cnt()", 7),
    ("fa(1) + fa(3)", 41 + 43), ("fb(1)", 0x00012345), ("fb(3)", 0xFFFE0003), ("fb(0)", 0),
    ("fn(2)", 0x5A), ("fn(1)", 0),
]
MAIN = ("void main(void) {\n    unsigned guard = 0x1234;\n"
        "    setf(1, 0x12345L); setf(3, -131069L); setn(2, 0x5A);\n" +
        "".join(f"    o[{i}] = (unsigned long)({c});\n" for i, (c, _) in enumerate(CASES)) +
        f"    o[{len(CASES)}] = guard;\n}}\n")
VAL = FUNCS + MAIN
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))
NAMES = ["leq", "lnq", "lnc", "llt", "lle", "lgt", "lge", "ult", "uge", "pcm", "neg", "sum",
         "cnt", "setf", "setn", "fb", "fa", "fn"]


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
        c, s = os.path.join(td, "idioms.c"), os.path.join(td, "idioms.s")
        open(c, "w", encoding="ascii", newline="\n").write(IDIOMS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        check("the idiom source compiles with --shape=mpw", r.returncode == 0,
              (r.stdout + r.stderr)[-300:])
        if r.returncode:
            print(f"\n{failures} failure(s)")
            return 1
        text = open(s).read()
        ins = {n: body(text, n) for n, _, _ in SEQS}
        check("all five functions are generated by the accumulator generator",
              all(v is not None for v in ins.values()),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(v is None for v in ins.values()):
            print(f"\n{failures} failure(s)")
            return 1
        for name, label, seq in SEQS:
            check(label, has_seq(ins[name], seq), ins[name])

    case = {"name": "acc_longcmp_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "accumulator generator"), (None, "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "val.c"), os.path.join(td, "val.s")
        open(c, "w", encoding="ascii", newline="\n").write(VAL)
        subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c], capture_output=True)
        text = open(s).read() if os.path.exists(s) else ""
        took = [ln.split()[3] for ln in text.splitlines()
                if "--- Function:" in ln and "(accumulator generator)" in ln]
        check("every function but main is generated by the accumulator generator",
              [n for n in took if n != "main"] == NAMES,
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
