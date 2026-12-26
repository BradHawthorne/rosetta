#!/usr/bin/env python3
"""The accumulator code generator: long and pointer values.  Ledger CG-acc-5.

Apple's FOLDERPRIV (MPW IIGS C; code resource $8018 id 1) keeps a 32-bit value in A (low word)
and X (high word).  Its idioms, by address:

    $080E  ptr = NULL                  STZ $F0 / STZ $F2
    $0861  return(ptr)                 LDX $F2 / LDA $F0, then the exit sequence
    $084C  hndl = NewHandle(...)       STX $EE / STA $EC
    $0F6D  global = f()                PHA / TXA / STA >global+2 / PLA / STA >global
    $0FF3  a long global               LDA >global+2 / TAX / LDA >global
    $0F29  (long) an unsigned          LDA ... / LDX #$0000
    $0F30  pointer + 2                 LDA $EE / CLC / ADC #$0002 / LDX $F0 / BCC +1 / INX
    $0F78  if (!(long result))         STX $F6 / ORA $F6 / BNE      ($F6: the first scratch word)
    $031D  a long argument             PEI (high) / PEI (low);  $0F2E computed: PHX / PHA
    $0EFD  return a constant           LDX #$0000 / LDA #$0000

Not yet measured, chosen here: a signed int to long is LDX #$0000 / TAY / BPL +1 / DEX; a long
in the direct page is tested with LDA low / ORA high; a constant is subtracted with SEC / SBC /
BCS +1 / DEX.

Checks:
  - each idiom above as an instruction sequence (and Apple's pointer-add bytes);
  - values, run in the simulator with --shape=mpw and without: widening both ways, a carry and
    a borrow into the high word, long arguments in order, long results, a zero test that depends
    on the high word alone, long globals, a 32-bit constant, narrowing.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """long gl;
extern long lf(void);
extern char *pf(void);
extern char *mk(long n, char *q);
char *nul(void) { char *p; p = 0; return p; }
long widen(unsigned u) { return (long)u; }
long swiden(int i) { return i; }
void sg(void) { gl = lf(); }
long lg(void) { return gl; }
char *adv(char *p) { char *q; q = p + 2; return q; }
long back(long v) { long y; y = v - 1; return y; }
char *call(long n, char *q) { return mk(n, q); }
void konst(void) { mk(5L, 0); }
int isnull(void) { int r; r = 2; if (!pf()) r = 1; return r; }
int tst(char *p) { if (p) return 1; return 2; }
long zero(void) { return 0; }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
long gl;
char buf[8];
long widen(unsigned u) { return (long)u; }
long swiden(int i) { return i; }
long addk(long x) { long y; y = x + 0x9000; y = y + 0x9000; return y; }
long subk(long x) { return x - 3; }
char *adv(char *p) { char *q; q = p + 2; return q; }
long pass(long a, long b) { gl = b; return a; }
long relay(long a, long b) { return pass(b, a); }
int isz(long v) { if (!v) return 1; return 2; }
int nz(char *p) { if (p) return 1; return 2; }
int callz(long v) { if (!pass(v, v)) return 1; return 2; }
long getg(void) { return gl; }
void setg(long v) { long t; t = v; gl = t; }
long zero(void) { long z; z = 0; return z; }
long k(void) { return 0x12345678L; }
int low(long v) { return (int)v; }
void main(void) {
    unsigned guard = 0x1234;
    o[0] = (unsigned long)widen(0xFFF0);
    o[1] = (unsigned long)swiden(-2);
    o[2] = (unsigned long)swiden(5);
    o[3] = (unsigned long)addk(0x7000L);
    o[4] = (unsigned long)subk(0x10001L);
    o[5] = (unsigned long)(adv(buf) - buf);
    o[6] = (unsigned long)relay(0x11112222L, 0x33334444L);
    o[7] = (unsigned long)getg();
    o[8] = (unsigned)isz(0L);
    o[9] = (unsigned)isz(0x10000L);
    o[10] = (unsigned)nz((char *)0);
    o[11] = (unsigned)nz(buf);
    o[12] = (unsigned)callz(0x20000L);
    o[13] = (unsigned)callz(0L);
    setg(0xABCD1234L);
    o[14] = (unsigned long)gl;
    o[15] = (unsigned long)zero();
    o[16] = (unsigned long)k();
    o[17] = (unsigned)low(0x12345678L);
    o[18] = guard;
}
"""
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(
    [0xFFF0, 0xFFFFFFFE, 5, 0x19000, 0xFFFE, 2, 0x33334444, 0x11112222, 1, 2, 2, 1, 2, 1,
     0xABCD1234, 0, 0x12345678, 0x5678, 0x1234])]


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

        names = ["nul", "widen", "swiden", "sg", "lg", "adv", "back", "call", "konst",
                 "isnull", "tst", "zero"]
        ins = {n: body(text, n) for n in names}
        check("all twelve functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              [n for n in names if ins[n] is None])
        if any(ins[n] is None for n in names):
            print(text[-1500:])
            print(f"\n{failures} failure(s)")
            return 1

        check("p = 0: STZ $F2 / STZ $F4;  return p: LDX $F4 / LDA $F2 / TAY",
              has_seq(ins["nul"], ["STZ $F2", "STZ $F4", "LDX $F4", "LDA $F2", "TAY"]),
              ins["nul"])
        check("(long) unsigned: LDA $FF / LDX #$0000",
              has_seq(ins["widen"], ["LDA $FF", "LDX #$0000", "TAY"]), ins["widen"])
        check("int to long: LDA $FF / LDX #$0000 / TAY / BPL / DEX",
              has_seq(ins["swiden"], ["LDA $FF", "LDX #$0000", "TAY", "BPL*", "DEX"]),
              ins["swiden"])
        # CG-mpw-data: a scalar global is in ~globals, reached through the data bank.
        check("gl = lf(): JSL lf / PHA / TXA / STA gl+2 / PLA / STA gl",
              has_seq(ins["sg"], ["JSL lf", "PHA", "TXA", "STA gl+2", "PLA", "STA gl"]),
              ins["sg"])
        check("return gl: LDA gl+2 / TAX / LDA gl",
              has_seq(ins["lg"], ["LDA gl+2", "TAX", "LDA gl", "TAY"]), ins["lg"])
        check("q = p + 2: LDA $FD / CLC / ADC #$0002 / LDX $FF / BCC / INX / STX $F0 / STA $EE",
              has_seq(ins["adv"], ["LDA $FD", "CLC", "ADC #$0002", "LDX $FF", "BCC*", "INX",
                                   "STX $F0", "STA $EE"]), ins["adv"])
        check("  bytes A5 FD 18 69 02 00 A6 FF 90 01 E8 86 F0 85 EE (Apple's $0F30 at its offsets)",
              bytes.fromhex("A5FD18690200A6FF9001E886F085EE") in data)
        check("y = v - 1: LDA $FD / SEC / SBC #$0001 / LDX $FF / BCS / DEX",
              has_seq(ins["back"], ["LDA $FD", "SEC", "SBC #$0001", "LDX $FF", "BCS*", "DEX"]),
              ins["back"])
        check("mk(n, q): PEI ($FF) / PEI ($FD) / PEI ($FB) / PEI ($F9) / JSL mk / PLY x4",
              has_seq(ins["call"], ["PEI ($FF)", "PEI ($FD)", "PEI ($FB)", "PEI ($F9)",
                                    "JSL mk", "PLY", "PLY", "PLY", "PLY"]), ins["call"])
        check("mk(5L, 0): PEA $0000 / PEA $0000 / PEA $0000 / PEA $0005 / JSL mk",
              has_seq(ins["konst"], ["PEA $0000", "PEA $0000", "PEA $0000", "PEA $0005",
                                     "JSL mk", "PLY", "PLY", "PLY", "PLY"]), ins["konst"])
        check("if (!pf()): JSL pf / STX $F6 / ORA $F6 / BNE",
              has_seq(ins["isnull"], ["JSL pf", "STX $F6", "ORA $F6", "BNE*"]), ins["isnull"])
        check("if (p): LDA $FD / ORA $FF / BEQ",
              has_seq(ins["tst"], ["LDA $FD", "ORA $FF", "BEQ*"]), ins["tst"])
        check("return 0: LDX #$0000 / LDA #$0000",
              has_seq(ins["zero"], ["LDX #$0000", "LDA #$0000", "TAY"]), ins["zero"])

    case = {"name": "acc_long_values", "lang": "c", "runtime": True, "load": 0x2000,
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
              took == ["widen", "swiden", "addk", "subk", "adv", "pass", "relay", "isz", "nz",
                       "callz", "getg", "setg", "zero", "k", "low"], took)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
