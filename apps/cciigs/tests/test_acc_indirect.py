#!/usr/bin/env python3
"""The accumulator code generator: calls through a pointer; ++ and --.  Ledger CG-acc-11.

    ++ and -- on a local or parameter   INC dp / DEC dp     (Apple's FOLDERPRIV $0DBC: DEC $EC
                                        for `--i`)
    elsewhere                           the value in A, INC A / DEC A, and the store
    a call through a pointer            the arguments as for any call, then the pointer
                                        (PEI / PEI when it is a local or parameter),
                                        JSL ~CALLIND, one PLY per argument word

~CALLIND is the owned runtime's routine (it takes the pointer off the stack and jumps); MPW's
own form for an indirect call has not been measured.

Checks:
  - each form above as an instruction sequence;
  - values, run in the simulator with --shape=mpw and without: a function chosen from a table,
    a callback with word and long arguments and results, a pointer held in a structure field;
    counters as locals, parameters, globals, fields and through pointers; pointer ++; a guard
    local in the caller.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

IDIOMS = """typedef int (*fn)(int, long);
struct V { fn f; int n; };
int g;
int cnt(int n) { int i; int r; r = 0; for (i = n; i != 0; --i) r = r + i; return r; }
int up(int n) { n++; return n; }
void gup(void) { ++g; }
void fup(struct V *v) { v->n++; }
int ind(fn f) { return f(1, 2L); }
int fld(struct V *v, int i) { return v->f(i, 3L); }
"""

VAL = """unsigned long *const o = (unsigned long *)0x14000;
typedef int (*fn)(int, long);
typedef long (*lfn)(long);
struct V { fn f; int n; };
int g;
char text[6];
int add(int a, long b) { return a + (int)b; }
int sub(int a, long b) { return a - (int)b; }
long twice(long v) { return v + v; }
fn table[2];
struct V rec;
int pick(int which, int a) { return table[which](a, 10L); }
int via(fn f, int a) { return f(a, 7L) + f(a, 1L); }
long lvia(lfn f, long v) { return f(v); }
int field(struct V *v) { return v->f(v->n, 2L); }
int cnt(int n) { int i; int r; r = 0; for (i = n; i != 0; --i) r = r + i; return r; }
int steps(int n) { n++; ++n; n--; n += 5; return n; }
void bump(struct V *v) { v->n++; ++g; g--; g++; }
int walk(char *p) { int n; n = 0; while (*p) { p++; n++; } return n; }
void main(void) {
    unsigned guard = 0x1234;
    table[0] = add; table[1] = sub;
    rec.f = sub; rec.n = 50;
    text[0] = 'a'; text[1] = 'b'; text[2] = 'c'; text[3] = 0;
    o[0] = (unsigned)pick(0, 5);
    o[1] = (unsigned)pick(1, 5);
    o[2] = (unsigned)via(add, 100);
    o[3] = (unsigned long)lvia(twice, 0x00018000L);
    o[4] = (unsigned)field(&rec);
    o[5] = (unsigned)cnt(10);
    o[6] = (unsigned)steps(1);
    g = 7;
    bump(&rec);
    o[7] = (unsigned)rec.n;
    o[8] = (unsigned)g;
    o[9] = (unsigned)walk(text);
    o[10] = guard;
}
"""
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(
    [15, 0xFFFB, 208, 0x00030000, 48, 55, 7, 51, 8, 3, 0x1234])]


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

        names = ["cnt", "up", "gup", "fup", "ind", "fld"]
        ins = {n: body(text, n) for n in names}
        check("all six functions are generated by the accumulator generator",
              all(ins[n] is not None for n in names),
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
        if any(ins[n] is None for n in names):
            print(f"\n{failures} failure(s)")
            return 1

        check("--i on a local: DEC $F2", "DEC $F2" in ins["cnt"], ins["cnt"])
        check("n++ on a parameter: INC $FF", "INC $FF" in ins["up"], ins["up"])
        check("++g on the unit's scalar global (absolute, CG-mpw-data): LDA g / INC A / STA g",
              has_seq(ins["gup"], ["LDA g", "INC A", "STA g"]), ins["gup"])
        check("v->n++: LDY #$0004 / LDA [$FD],Y / INC A / LDY #$0004 / STA [$FD],Y",
              has_seq(ins["fup"], ["LDY #$0004", "LDA [$FD],Y", "INC A", "LDY #$0004",
                                   "STA [$FD],Y"]), ins["fup"])
        check("f(1, 2L): PEA $0000 / PEA $0002 / PEA $0001 / PEI ($FF) / PEI ($FD) / "
              "JSL ~CALLIND / PLY x3",
              has_seq(ins["ind"], ["PEA $0000", "PEA $0002", "PEA $0001", "PEI ($FF)",
                                   "PEI ($FD)", "JSL ~CALLIND", "PLY", "PLY", "PLY"]),
              ins["ind"])
        check("v->f(i, 3L): the arguments, then the field through the pointer, PHX / PHA / "
              "JSL ~CALLIND",
              has_seq(ins["fld"], ["PEA $0000", "PEA $0003", "PEI ($FF)", "LDY #$0002",
                                   "LDA [$FB],Y", "TAX", "LDA [$FB]", "PHX", "PHA",
                                   "JSL ~CALLIND", "PLY", "PLY", "PLY"]), ins["fld"])

    case = {"name": "acc_indirect_values", "lang": "c", "runtime": True, "load": 0x2000,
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
        want = ["add", "sub", "twice", "pick", "via", "lvia", "field", "cnt", "steps", "bump",
                "walk"]
        check("every function but main is generated by the accumulator generator",
              [t for t in took if t != "main"] == want,
              "\n".join(ln for ln in text.splitlines() if "generator" in ln))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
