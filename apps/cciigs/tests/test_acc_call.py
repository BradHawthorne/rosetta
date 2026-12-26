#!/usr/bin/env python3
"""The accumulator code generator: calls.  Ledger CG-acc-4.

Apple's FOLDERPRIV (MPW IIGS C; code resource $8018 id 1) pushes each argument in one
instruction where it can, calls, and removes the arguments one word at a time:

    $031D  setup_controls(window)      PEI ($FD) / PEI ($FB) / JSL / PLY / PLY
    $0EE0  malloc(len + 16 + 2)        ... ADC #$0002 / PHA / JSL / PLY
    $08D7  a constant argument         PEA $0001

The arguments are pushed last first; the callee's word result is in A.  PLY changes the flags,
so a result that is only tested is followed by TAX (Apple's form for that case is not yet
measured).

Checks:
  - a local or parameter argument is PEI, a constant PEA, a computed one PHA; a global is
    LDA / PHA; each call is JSL and one PLY per argument word; no argument goes through the
    direct-page scratch bytes 0..15 of the stack generator;
  - a call statement, a call whose result is discarded, a call in an expression, a call as
    an argument of another call, a call in a condition;
  - values, run in the simulator with --shape=mpw and without: the callee sees the arguments
    in order; nested calls; a temporary that lives across a call; recursion; calls between
    the two generators in both directions; a guard local in the caller.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """extern int ext(int a, int b);
extern void vext(void);
extern int one(int a);
extern int gv;
void stmt(void) { vext(); }
int args(int p) { int r; r = 5; return ext(r, p); }
int konst(int p) { return ext(7, p + 1); }
int glob(void) { return one(gv); }
void drop(int p) { ext(p, p); }
int nest(int a, int b) { return ext(one(a), b); }
int cond(int a) { int r; r = 2; if (one(a)) r = 1; return r; }
int expr(int a, int b) { return (a - b) - one(b); }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
int trace;
int mix(int a, int b, int c) { trace = trace + 1; return a - b - b - c - c - c; }
int inc(int a) { return a + 1; }
int twice(int a) { return inc(inc(a)); }
int order(int a, int b) { return mix(a, b, 3) - mix(b, a, 1); }
int keep(int a, int b) { return (a - b) - (inc(a) - inc(b + b)); }
int fact(int n) { if (n <= 1) return 1; return n + fact(n - 1); }
int tested(int a) { if (inc(a)) return 7; return 8; }
long wide(int a) { return 0x10000L + inc(a); }
int viawide(int a) { int r; r = a; return inc(r) + inc(r + 1); }
void bump(void) { trace = trace + 10; }
void run(int a) { bump(); inc(a); bump(); }
void main(void) {
    unsigned guard = 0x1234;
    trace = 0;
    o[0] = (unsigned)mix(100, 10, 1);
    o[1] = (unsigned)twice(5);
    o[2] = (unsigned)order(50, 4);
    o[3] = (unsigned)keep(20, 6);
    o[4] = (unsigned)fact(10);
    o[5] = (unsigned)tested(-1);
    o[6] = (unsigned)tested(4);
    o[7] = (unsigned long)wide(8);
    o[8] = (unsigned)viawide(3);
    run(1);
    o[9] = (unsigned)trace;
    o[10] = guard;
}
"""
# mix(100,10,1) = 100-20-3 = 77.  twice(5) = 7.  order(50,4) = mix(50,4,3) - mix(4,50,1)
# = (50-8-9) - (4-100-3) = 33 + 99 = 132.  keep(20,6) = 14 - (21 - 13) = 6.
# fact(10) = 10+9+...+2+1 = 55.  tested(-1): inc = 0 -> 8.  tested(4) -> 7.
# wide(8) = 0x10009.  viawide(3) = 4 + 5 = 9.  trace: mix x3 = 3, then run: +20 = 23.
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(
    [77, 7, 132, 6, 55, 8, 7, 0x10009, 9, 23, 0x1234])]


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

        names = ["stmt", "args", "konst", "glob", "drop", "nest", "cond", "expr"]
        ins = {n: body(text, n) for n in names}
        check("all eight functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              [n for n in names if ins[n] is None])
        if any(ins[n] is None for n in names):
            print(text[-1500:])
            print(f"\n{failures} failure(s)")
            return 1

        check("vext(): JSL with nothing pushed or removed",
              has_seq(ins["stmt"], ["TCS", "JSL vext", "TSC"]), ins["stmt"])
        check("ext(r, p): PEI ($FF) / PEI ($F2) / JSL ext / PLY / PLY",
              has_seq(ins["args"], ["PEI ($FF)", "PEI ($F2)", "JSL ext", "PLY", "PLY"]),
              ins["args"])
        check("ext(7, p + 1): LDA $FF / CLC / ADC #$0001 / PHA / PEA $0007 / JSL ext",
              has_seq(ins["konst"], ["LDA $FF", "CLC", "ADC #$0001", "PHA", "PEA $0007",
                                     "JSL ext", "PLY", "PLY"]), ins["konst"])
        check("one(gv): LDA gv / PHA / JSL one / PLY",
              has_seq(ins["glob"], ["LDA gv", "PHA", "JSL one", "PLY"]), ins["glob"])
        check("a discarded result: PEI / PEI / JSL ext / PLY / PLY, then the exit",
              has_seq(ins["drop"], ["PEI ($FF)", "PEI ($FF)", "JSL ext", "PLY", "PLY", "TSC"]),
              ins["drop"])
        check("ext(one(a), b): PEI ($FF) / PEI ($FD) / JSL one / PLY / PHA / JSL ext",
              has_seq(ins["nest"], ["PEI ($FF)", "PEI ($FD)", "JSL one", "PLY", "PHA",
                                    "JSL ext", "PLY", "PLY"]), ins["nest"])
        check("if (one(a)): ... JSL one / PLY / TAX / BEQ",
              has_seq(ins["cond"], ["JSL one", "PLY", "TAX", "BEQ*"]), ins["cond"])
        check("(a - b) - one(b): the call's result goes to a scratch word, then LDA a / SEC / SBC b",
              has_seq(ins["expr"], ["JSL one", "PLY", "STA $F2", "LDA $FD", "SEC", "SBC $FF",
                                    "SEC", "SBC $F2"]), ins["expr"])
        used = [i for n in names for i in ins[n]
                if i.split()[-1] in ("$%02X" % k for k in range(16))]
        check("nothing addresses the stack generator's scratch bytes $00..$0F", not used, used)

    case = {"name": "acc_call_values", "lang": "c", "runtime": True, "load": 0x2000,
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
        check("the value source's word functions are generated by the accumulator generator",
              took == ["mix", "inc", "twice", "order", "keep", "fact", "tested", "wide",
                       "viawide", "bump", "run", "main"], took)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
