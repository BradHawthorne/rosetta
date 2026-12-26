#!/usr/bin/env python3
"""The accumulator code generator: a sparse switch; long logic on an address.  Ledger CG-acc-18.

A switch whose cases are too far apart for a table is a chain of comparisons.  The front end
keeps the selector on its stack (PC_DUP / PC_LDC / PC_EQU / PC_TJP per case, PC_POP at each
target).  Apple's MPW C keeps it in A (FOLDERPRIV $0630..$065A, CDEV):

    CMP #$1000 / BNE +3 / BRL case     ; a far case: BEQ relaxed by the assembler
    ...
    CMP #$6000 / BEQ case
    BRL default

The same is generated here: the selector once into A, then CMP #k / BEQ per case.

LogonCDEV ORs a function's address with a constant to make a filter-procedure reference
(`(long)myFilterProc | 0xC0000000L`): LDA #name / LDX #^name, then the constant word by word.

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

FUNCS = """int g;
int sp1(int a) {
    switch (a) {
    case 0x1000: return 1;
    case 0x2000: return 2;
    case 0x3000: return 3;
    case 0x6000: return 6;
    default: return 9;
    }
}
int sp2(int a) {
    int r;
    r = 0;
    switch (a) {
    case 127: r = 1; break;
    case 24: r = 2;
    case 9: r = r + 4; break;
    case -300: r = 7; break;
    }
    return r;
}
int sp3(char c) {
    switch (c) {
    case 'a': return 1;
    case 'z': return 2;
    case 13: return 3;
    }
    return 0;
}
int sp4(int n) {
    int i;
    int t;
    t = 0;
    for (i = 0; i < n; i++) {
        switch (i * 100) {
        case 100: t = t + 1; break;
        case 300: continue;
        case 500: t = t + 10; break;
        default: t = t + 100; break;
        }
    }
    return t;
}
void cb(void) { g = g + 1; }
long fref(void) { return (long)cb | 0xC0000000L; }
long fmask(void) { return (long)cb & 0x0000FFFFL; }
"""
NAMES = ["sp1", "sp2", "sp3", "sp4", "cb", "fref", "fmask"]


def sp1(a):
    return {0x1000: 1, 0x2000: 2, 0x3000: 3, 0x6000: 6}.get(a, 9)


def sp2(a):
    return {127: 1, 24: 6, 9: 4, -300: 7}.get(a, 0)


def sp3(c):
    return {ord('a'): 1, ord('z'): 2, 13: 3}.get(c, 0)


CASES = ([(f"sp1(0x{a:X})", sp1(a)) for a in (0x1000, 0x2000, 0x3000, 0x6000, 0x4000, 0)] +
         [(f"sp2({a})", sp2(a)) for a in (127, 24, 9, -300, 300, 0)] +
         [(f"sp3({a})", sp3(a)) for a in (ord('a'), ord('z'), 13, 14)] +
         [("sp4(7)", 100 + 1 + 100 + 100 + 10 + 100), ("sp4(1)", 100)] +
         [("(unsigned)(fref() >> 16)", 0xC000), ("(unsigned)(fmask() >> 16)", 0),
          ("(unsigned)fref() == (unsigned)fmask()", 1)])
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
        c, s = os.path.join(td, "sp.c"), os.path.join(td, "sp.s")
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
        check("all seven functions are generated by the accumulator generator",
              all(v is not None for v in ins.values()),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(v is None for v in ins.values()):
            print(f"\n{failures} failure(s)")
            return 1
        check("sp1: LDA $FF once, then CMP #k / BEQ per case and BRA to the default "
              "(Apple's $0630)",
              has_seq(ins["sp1"], ["LDA $FF", "CMP #$1000", "BEQ*", "CMP #$2000", "BEQ*",
                                   "CMP #$3000", "BEQ*", "CMP #$6000", "BEQ*", "BRA*"]),
              ins["sp1"])
        check("sp2: a negative case is CMP #$FED4",
              has_seq(ins["sp2"], ["LDA $FF", "CMP #$007F", "BEQ*", "CMP #$0018", "BEQ*",
                                   "CMP #$0009", "BEQ*", "CMP #$FED4", "BEQ*"]), ins["sp2"])
        check("fref: LDA #cb / LDX #^cb / ORA #$0000 / PHA / TXA / ORA #$C000 / TAX / PLA",
              has_seq(ins["fref"], ["LDA #cb", "LDX #^cb", "ORA #$0000", "PHA", "TXA",
                                    "ORA #$C000", "TAX", "PLA"]), ins["fref"])

    case = {"name": "acc_sparse_values", "lang": "c", "runtime": True, "load": 0x2000,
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
