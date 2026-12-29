#!/usr/bin/env python3
"""The accumulator code generator: multiply, divide, shifts, long and/or/xor.  Ledger CG-acc-13.

Apple's MPW C code (FOLDERPRIV):

  - a long ANDed with a constant, word by word ($0D6F, synchronize):
        LDA >g+2 / TAX / LDA >g / AND #$FF00 / PHA / TXA / AND #$FFFF / TAX / PLA
    (bytes 29 00 FF 48 8A 29 FF FF AA 68);
  - a word shifted by a constant, in line ($0480): LDA $D6 / LSR A / LSR A / AND #$0001.

Chosen here, not measured in Apple's code:

  - word multiply, divide, remainder and a shift by a variable call the owned runtime with both
    operands pushed and the result pulled: PEI a / PEI b / JSL ~MUL16 / PLA; the long forms the
    same with PLA / PLX;
  - a word multiplied by a power of two is shifted; a shift by 8 or more starts with XBA;
  - a signed word shifted right by a constant: CMP #$8000 / ROR A per bit;
  - two longs and/or/xor in line: op lo / TAY / TXA / op hi / TAX / TYA;
  - ~x on a word EOR #$FFFF; on a long both words; -x on a long in line.

Checks: each form as an instruction sequence; Apple's bytes for the long AND; values in the
simulator with --shape=mpw and without; every function but main on the accumulator generator.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """long g;
int mul(int a, int b) { return a * b; }
unsigned bit(unsigned a) { return (a >> 2) & 1; }
int m4(int a) { return a * 4; }
int sar(int a) { return a >> 2; }
unsigned hi(unsigned a) { return a >> 9; }
int shv(int a, int n) { return a << n; }
int inv(int a) { return ~a; }
long landc(void) { return g & 0xFFFFFF00L; }
long lmul(long a, long b) { return a * b; }
long lor(long a, long b) { return a | b; }
long lshl(long a, int n) { return a << n; }
long lnot(long a) { return ~a; }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
long gl = 0x12345678L;
int mul(int a, int b) { return a * b; }
unsigned umul(unsigned a, unsigned b) { return a * b; }
int dv(int a, int b) { return a / b; }
int md(int a, int b) { return a % b; }
unsigned udv(unsigned a, unsigned b) { return a / b; }
unsigned umd(unsigned a, unsigned b) { return a % b; }
int shl(int a, int n) { return a << n; }
unsigned shr(unsigned a, int n) { return a >> n; }
int sar(int a, int n) { return a >> n; }
int shc(int a) { return (a << 3) + (a >> 2); }
unsigned ushc(unsigned a) { return ((a >> 2) & 1) + (a >> 9) + (a << 10); }
int m8(int a) { return a * 8; }
int inv(int a) { return ~a; }
int mix(int a, int b, int c) { return a * b + c * (a - b); }
long lmul(long a, long b) { return a * b; }
unsigned long ulmul(unsigned long a, unsigned long b) { return a * b; }
long ldv(long a, long b) { return a / b; }
long lmd(long a, long b) { return a % b; }
unsigned long uldv(unsigned long a, unsigned long b) { return a / b; }
unsigned long ulmd(unsigned long a, unsigned long b) { return a % b; }
long lshl(long a, int n) { return a << n; }
unsigned long lshr(unsigned long a, int n) { return a >> n; }
long lsar(long a, int n) { return a >> n; }
long lshc(long a) { return a << 4; }
long land(long a, long b) { return a & b; }
long landc(void) { return gl & 0xFFFFFF00L; }
long lor(long a, long b) { return a | b; }
long lxor(long a, long b) { return a ^ b; }
long lorc(long a) { return 0x00010001L | a; }
long lneg(long a) { return -a; }
long lnot(long a) { return ~a; }
long lmix(long a, int b) { return a * b + (gl & (a | 0xFFL)); }
int cond(int a, long b) { if (a * 3) { if (b & 0x10000L) return 1; return 2; } return 3; }
void main(void) {
    unsigned guard = 0x1234;
    o[0] = (unsigned)mul(-7, 13);
    o[1] = umul(300, 200);
    o[2] = (unsigned)dv(-100, 7);
    o[3] = (unsigned)md(-100, 7);
    o[4] = udv(60000, 7);
    o[5] = umd(60000, 7);
    o[6] = (unsigned)shl(3, 5);
    o[7] = shr(0x8000, 3);
    o[8] = (unsigned)sar(-256, 3);
    o[9] = (unsigned)shc(-20);
    o[10] = ushc(0x8604);
    o[11] = (unsigned)m8(-5);
    o[12] = (unsigned)inv(0x00FF);
    o[13] = (unsigned)mix(5, 3, -4);
    o[14] = (unsigned long)lmul(-70000L, 3L);
    o[15] = ulmul(70000L, 60000L);
    o[16] = (unsigned long)ldv(-1000000L, 7L);
    o[17] = (unsigned long)lmd(-1000000L, 7L);
    o[18] = uldv(4000000000UL, 1000L);
    o[19] = ulmd(4000000000UL, 1001L);
    o[20] = (unsigned long)lshl(0x00012345L, 12);
    o[21] = lshr(0x80000000UL, 20);
    o[22] = (unsigned long)lsar(-1048576L, 18);
    o[23] = (unsigned long)lshc(0x01234567L);
    o[24] = (unsigned long)land(0x12345678L, 0x0FF00FF0L);
    o[25] = (unsigned long)landc();
    o[26] = (unsigned long)lor(0x10000001L, 0x00220000L);
    o[27] = (unsigned long)lxor(0x12345678L, -1L);
    o[28] = (unsigned long)lorc(0x00100010L);
    o[29] = (unsigned long)lneg(0x00010000L);
    o[30] = (unsigned long)lneg(5L);
    o[31] = (unsigned long)lnot(0x0000FFFFL);
    o[32] = (unsigned long)lmix(100000L, 3);
    o[33] = (unsigned)cond(1, 0x10000L);
    o[34] = (unsigned)cond(1, 0xFFFFL);
    o[35] = (unsigned)cond(0, 0L);
    o[36] = guard;
}
"""


def w(x):
    return x & 0xFFFF


def lw(x):
    return x & 0xFFFFFFFF


WANT = [
    w(-91), w(60000), w(-14), w(-2), 60000 // 7, 60000 % 7,
    96, 0x1000, w(-32), w((-20 << 3) + (-20 >> 2)),
    w(((0x8604 >> 2) & 1) + (0x8604 >> 9) + (0x8604 << 10)),
    w(-40), 0xFF00, w(5 * 3 + -4 * (5 - 3)),
    lw(-210000), lw(70000 * 60000), lw(-142857), lw(-1),
    4000000000 // 1000, 4000000000 % 1001,
    0x12345000, 0x800, lw(-4), 0x12345670,
    0x12345678 & 0x0FF00FF0, 0x12345600, 0x10220001, 0x12345678 ^ 0xFFFFFFFF,
    0x00110011, 0xFFFF0000, lw(-5), 0xFFFF0000,
    lw(300000 + (0x12345678 & (100000 | 0xFF))),
    1, 2, 3, 0x1234,
]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(WANT)]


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


SEQS = [
    ("mul", "a * b: PEI ($FD) / PEI ($FF) / JSL ~MUL16 / PLA",
     ["PEI ($FD)", "PEI ($FF)", "JSL ~MUL16", "PLA"]),
    ("bit", "(a >> 2) & 1: LDA $FF / LSR A / LSR A / AND #$0001 (Apple's $0480)",
     ["LDA $FF", "LSR A", "LSR A", "AND #$0001"]),
    ("m4", "a * 4: LDA $FF / ASL A / ASL A", ["LDA $FF", "ASL A", "ASL A", "TAY"]),
    ("sar", "signed a >> 2: CMP #$8000 / ROR A, twice",
     ["LDA $FF", "CMP #$8000", "ROR A", "CMP #$8000", "ROR A", "TAY"]),
    ("hi", "unsigned a >> 9: XBA / AND #$00FF / LSR A",
     ["LDA $FF", "XBA", "AND #$00FF", "LSR A", "TAY"]),
    ("shv", "a << n: inline variable 16-bit shift loop (Wave 4c)",
     ["LDA $FF", "AND #$000F", "TAX", "LDA $FD", "BRA*", "ASL A", "DEX", "BPL*"]),
    ("inv", "~a: LDA $FF / EOR #$FFFF", ["LDA $FF", "EOR #$FFFF", "TAY"]),
    ("landc", "g & 0xFFFFFF00: AND #$FF00 / PHA / TXA / AND #$FFFF / TAX / PLA (Apple's $0D78)",
     ["LDA*", "TAX", "LDA*", "AND #$FF00", "PHA", "TXA", "AND #$FFFF", "TAX", "PLA"]),
    ("lmul", "long a * b: four PEI / JSL ~MUL32 / PLA / PLX",
     ["PEI ($FB)", "PEI ($F9)", "PEI ($FF)", "PEI ($FD)", "JSL ~MUL32", "PLA", "PLX"]),
    ("lor", "long a | b: LDX $FB / LDA $F9 / ORA $FD / TAY / TXA / ORA $FF / TAX / TYA",
     ["LDX $FB", "LDA $F9", "ORA $FD", "TAY", "TXA", "ORA $FF", "TAX", "TYA"]),
    ("lshl", "long a << n: the long, the count widened, JSL ~SHL32 / PLA / PLX",
     ["PEI ($FD)", "PEI ($FB)", "LDA $FF", "LDX #$0000", "TAY", "BPL*", "DEX", "PHX", "PHA",
      "JSL ~SHL32", "PLA", "PLX"]),
    ("lnot", "long ~a: EOR #$FFFF / TAY / TXA / EOR #$FFFF / TAX / TYA",
     ["LDX $FF", "LDA $FD", "EOR #$FFFF", "TAY", "TXA", "EOR #$FFFF", "TAX", "TYA"]),
]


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

        names = [n for n, _, _ in SEQS]
        ins = {n: body(text, n) for n in names}
        check("all twelve functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(ins[n] is None for n in names):
            print(f"\n{failures} failure(s)")
            return 1
        for name, label, seq in SEQS:
            check(label, has_seq(ins[name], seq), ins[name])
        check("  bytes 29 00 FF 48 8A 29 FF FF AA 68 (Apple's form)",
              bytes.fromhex("2900FF488A29FFFFAA68") in data)

    case = {"name": "acc_arith_values", "lang": "c", "runtime": True, "load": 0x2000,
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
        fell = [ln for ln in text.splitlines() if "generator" in ln and "not covered" in ln]
        check("every function but main is generated by the accumulator generator",
              len([t for t in took if t != "main"]) == 33 and not
              [ln for ln in text.splitlines()
               if "--- Function:" in ln and "accumulator" not in ln and " main" not in ln],
              "\n".join(fell))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
