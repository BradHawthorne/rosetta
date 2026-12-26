#!/usr/bin/env python3
"""The accumulator code generator: the address of a local; char results.  Ledger CG-acc-12.

Apple's MPW C code pushes the address of a local as a bank word of zero and the direct-page
register plus the local's offset (CALCULATOR and ARCHIVER, 14 and more sites each):

    F4 00 00   PEA  $0000
    7B         TDC
    18         CLC
    69 nn 00   ADC  #offset
    48         PHA

As a value in A and X it is TDC / CLC / ADC #offset / LDX #$0000 (chosen here; not measured).

Checks:
  - a local array passed to a function: PEA $0000 / TDC / CLC / ADC #$00EE / PHA, and the bytes
    F4 00 00 7B 18 69 EE 00 48;
  - `p = &x`: TDC / CLC / ADC #offset / LDX #$0000, then the store;
  - a function that returns char, and a call of one;
  - values, run in the simulator with --shape=mpw and without: locals filled and exchanged
    through their addresses, a local array indexed by a variable, a local structure passed by
    address, char results; a guard local in the caller.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """extern void take(char *p, int n);
extern char cget(void);
void addr(void) { char buf[8]; take(buf, 8); }
int val(void) { int x; int *p; p = &x; *p = 5; return x; }
int who(void) { return cget(); }
char ret(int v) { return (char)v; }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
struct S { int a; long b; char c; };
void set(int *p, int v) { *p = v; }
void swap(int *a, int *b) { int t; t = *a; *a = *b; *b = t; }
void fill(char *p, int n) { int i; for (i = 0; i < n; i++) p[i] = (char)(i + 65); }
void init(struct S *s) { s->a = 7; s->b = 0x00010002L; s->c = 9; }
char low(int v) { return (char)v; }
int both(void) { int x; int y; set(&x, 30); set(&y, 12); swap(&x, &y); return x - y; }
int arr(int k) { char buf[8]; fill(buf, 8); return buf[k] + buf[0]; }
long rec(void) { struct S s; init(&s); return s.b + s.a + s.c; }
int chr(int v) { return low(v) + 1; }
int self(void) { int x; int *p; p = &x; *p = 77; return x; }
void main(void) {
    unsigned guard = 0x1234;
    o[0] = (unsigned)both();
    o[1] = (unsigned)arr(3);
    o[2] = (unsigned long)rec();
    o[3] = (unsigned)chr(0x1FE);
    o[4] = (unsigned)self();
    o[5] = guard;
}
"""
# both: x = 12, y = 30 after the swap -> -18.  arr(3): 'D' + 'A' = 68 + 65.
# rec: 0x10002 + 7 + 9.  chr(0x1FE): (char)0xFE = -2, + 1 = -1.
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(
    [0xFFEE, 133, 0x00010012, 0xFFFF, 77, 0x1234])]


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

        names = ["addr", "val", "who", "ret"]
        ins = {n: body(text, n) for n in names}
        check("all four functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(ins[n] is None for n in names):
            print(f"\n{failures} failure(s)")
            return 1

        check("take(buf, 8): PEA $0008 / PEA $0000 / TDC / CLC / ADC #$00EE / PHA / JSL take",
              has_seq(ins["addr"], ["PEA $0008", "PEA $0000", "TDC", "CLC", "ADC #$00EE", "PHA",
                                    "JSL take", "PLY", "PLY", "PLY"]), ins["addr"])
        check("  bytes F4 00 00 7B 18 69 EE 00 48 (Apple's form)",
              bytes.fromhex("F400007B1869EE0048") in data)
        check("p = &x: TDC / CLC / ADC #$00F4 / LDX #$0000 / STX $F2 / STA $F0",
              has_seq(ins["val"], ["TDC", "CLC", "ADC #$00F4", "LDX #$0000", "STX $F2",
                                   "STA $F0"]), ins["val"])
        check("a call of a char function: JSL cget / AND #$00FF / CMP #$0080 / BCC / ORA #$FF00",
              has_seq(ins["who"], ["JSL cget", "AND #$00FF", "CMP #$0080", "BCC*", "ORA #$FF00"]),
              ins["who"])
        check("a function that returns char: LDA $FF, then the exit",
              has_seq(ins["ret"], ["LDA $FF", "TAY"]), ins["ret"])

    case = {"name": "acc_addr_values", "lang": "c", "runtime": True, "load": 0x2000,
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
        want = ["set", "swap", "fill", "init", "low", "both", "arr", "rec", "chr", "self"]
        check("every function but main is generated by the accumulator generator",
              [t for t in took if t != "main"] == want,
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
