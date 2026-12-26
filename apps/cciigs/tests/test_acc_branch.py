#!/usr/bin/env python3
"""The accumulator code generator: conditions, branches, one exit.  Ledger CG-acc-3.

Apple's FOLDERPRIV (MPW IIGS C; code resource $8018 id 1) tests a condition in A and branches
on the flags; it never makes a 0/1 value for an `if`.  Its idioms, by address:

    $0046  if (_toolErr == 100)        LDA _toolErr / CMP #$0064 / BNE else
    $0850  if (!_toolErr)              LDA _toolErr / BNE else
    $101E  if (saveErr)                LDA $F4 / BEQ else
    $0709  if ((refNum = ...) >= 0)    SEC / SBC #$0000 / BVS +3 / EOR #$8000 / BPL else
                                       (after the EOR, N set means left >= right, signed)
    $0011  retCode = 0                 STZ $DE
    $0F85  return in mid-function      the value in A, then a branch to the one exit sequence

Checks:
  - each idiom above, as bytes or as the instruction sequence;
  - an unsigned `<` is CMP / BCS else; a store to a parameter is STA at the parameter's offset;
  - a function with two returns has one exit sequence (one RTL);
  - values, run in the simulator with --shape=mpw and without: the six relations, signed
    (across the overflow boundary) and unsigned; loops; early returns; with a guard local in
    the caller.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """extern int err;
int eq100(void) { int r; r = 2; if (err == 100) r = 1; return r; }
int noterr(void) { int r; r = 2; if (!err) r = 1; return r; }
int truth(int p) { int r; r = p; if (r) return -r; return 3; }
int geq0(int x) { int r; r = 2; if (x >= 0) r = 1; return r; }
int ult(unsigned a, unsigned b) { int r; r = 2; if (a < b) r = 1; return r; }
int zero(void) { int r; r = 0; return r; }
int down(int n) { while (n != 0) { n = n - 1; } return n; }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
int g;
int rel(int a, int b) {
    int r;
    r = 0;
    if (a < b) r = r + 1;
    if (a <= b) r = r + 2;
    if (a > b) r = r + 4;
    if (a >= b) r = r + 8;
    if (a == b) r = r + 16;
    if (a != b) r = r + 32;
    return r;
}
int urel(unsigned a, unsigned b) {
    int r;
    r = 0;
    if (a < b) r = r + 1;
    if (a <= b) r = r + 2;
    if (a > b) r = r + 4;
    if (a >= b) r = r + 8;
    if (a == b) r = r + 16;
    if (a != b) r = r + 32;
    return r;
}
int sumto(int n) { int s; s = 0; while (n > 0) { s = s + n; n = n - 1; } return s; }
int pick(int a) {
    if (a == 1) return 10;
    if (a == 2) return 20;
    if (!a) return 30;
    return 40;
}
int sign(int a) { if (a < 0) return -1; else if (a > 0) return 1; return 0; }
void setif(int a) { if (a) g = 5; else g = 6; }
void main(void) {
    unsigned guard = 0x1234;
    o[0] = (unsigned)rel(3, 5);
    o[1] = (unsigned)rel(5, 3);
    o[2] = (unsigned)rel(4, 4);
    o[3] = (unsigned)rel(-30000, 30000);
    o[4] = (unsigned)rel(30000, -30000);
    o[5] = (unsigned)rel(-5, -3);
    o[6] = (unsigned)urel(3, 5);
    o[7] = (unsigned)urel(0xFFF0, 16);
    o[8] = (unsigned)urel(7, 7);
    o[9] = (unsigned)sumto(10);
    o[10] = (unsigned)pick(1);
    o[11] = (unsigned)pick(2);
    o[12] = (unsigned)pick(0);
    o[13] = (unsigned)pick(9);
    o[14] = (unsigned)sign(-7);
    o[15] = (unsigned)sign(7);
    o[16] = (unsigned)sign(0);
    setif(1);
    o[17] = (unsigned)g;
    setif(0);
    o[18] = (unsigned)g;
    o[19] = guard;
}
"""
LT, GT, EQ = 1 + 2 + 32, 4 + 8 + 32, 2 + 8 + 16
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(
    [LT, GT, EQ, LT, GT, LT, LT, GT, EQ, 55, 10, 20, 30, 40, 0xFFFF, 1, 0, 5, 6, 0x1234])]


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def body(text, name):
    """The instructions of one function: mnemonic and operand, labels dropped."""
    part = text.split(f"--- Function: {name} (accumulator generator)")
    if len(part) < 2:
        return None
    out = []
    for ln in part[1].split("ENDP")[0].splitlines()[1:]:
        ln = ln.split(";")[0]
        if not ln.strip() or "PROC" in ln:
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
    cc, asm = vh._explicit("--cc"), vh._explicit("--as")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s, obj = (os.path.join(td, "idioms" + x) for x in (".c", ".s", ".obj"))
        open(c, "w", encoding="ascii", newline="\n").write(IDIOMS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        check("the idiom source compiles with --shape=mpw", r.returncode == 0,
              (r.stdout + r.stderr)[-300:])
        if r.returncode:
            print(f"\n{failures} failure(s)")
            return 1
        text = open(s).read()
        ra = subprocess.run([asm, s, "-o", obj], capture_output=True, text=True)
        check("and assembles", ra.returncode == 0 and os.path.exists(obj),
              (ra.stdout + ra.stderr)[-300:])
        data = open(obj, "rb").read() if os.path.exists(obj) else b""

        names = ["eq100", "noterr", "truth", "geq0", "ult", "zero", "down"]
        ins = {n: body(text, n) for n in names}
        check("all seven functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              [n for n in names if ins[n] is None])
        if any(ins[n] is None for n in names):
            print(text[-1500:])
            print(f"\n{failures} failure(s)")
            return 1

        check("err == 100: LDA err / CMP #$0064 / BNE",
              has_seq(ins["eq100"], ["LDA err", "CMP #$0064", "BNE*"]), ins["eq100"])
        check("  bytes CMP #$0064 / BNE +5 / LDA #1 / STA $F4",
              bytes.fromhex("C96400D005A9010085F4") in data)
        check("!err: LDA err / BNE (no compare, no 0/1 value)",
              has_seq(ins["noterr"], ["LDA err", "BNE*"]), ins["noterr"])
        check("if (r): LDA $F2 / BEQ",
              has_seq(ins["truth"], ["LDA $F2", "BEQ*"]), ins["truth"])
        check("x >= 0: LDA $FF / SEC / SBC #$0000 / BVS / EOR #$8000 / BPL",
              has_seq(ins["geq0"], ["LDA $FF", "SEC", "SBC #$0000", "BVS*", "EOR #$8000", "BPL*"]),
              ins["geq0"])
        check("  bytes A5 FF 38 E9 00 00 70 03 49 00 80 10 05",
              bytes.fromhex("A5FF38E90000700349008010 05") in data)
        check("unsigned a < b: LDA $FD / CMP $FF / BCS",
              has_seq(ins["ult"], ["LDA $FD", "CMP $FF", "BCS*"]), ins["ult"])
        check("r = 0: STZ $F4", "STZ $F4" in ins["zero"], ins["zero"])
        check("n = n - 1 stores to the parameter: LDA $FF / SEC / SBC #$0001 / STA $FF",
              has_seq(ins["down"], ["LDA $FF", "SEC", "SBC #$0001", "STA $FF"]), ins["down"])
        check("two returns, one exit sequence (one RTL)",
              ins["truth"].count("RTL") == 1 and ins["truth"].count("PLD") == 1, ins["truth"])
        check("  the early return branches to it with the value in A",
              has_seq(ins["truth"], ["EOR #$FFFF", "INC A", "B*"]), ins["truth"])

    case = {"name": "acc_branch_values", "lang": "c", "runtime": True, "load": 0x2000,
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
        check("the value source's functions, main too, are generated by the accumulator generator",
              took == ["rel", "urel", "sumto", "pick", "sign", "setif", "main"], took)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
