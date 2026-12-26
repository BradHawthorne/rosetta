#!/usr/bin/env python3
"""The default shape uses the accumulator generator; the forms only MPW IIGS C's bytes need stay
under --shape=mpw.  Ledger CG-acc-default.

The accumulator generator (gen_acc.c) keeps the value in A and the frame in the direct page; the
stack generator pushes every operand.  On the corpus C files that compile, the accumulator
generator's output (--shape=mpw) was 94,597 bytes of OMF against the stack generator's 116,733
(109,423 at -O2).  The default shape now uses it too, for every function it covers.

Three of its forms exist only to match Apple's bytes, and cost bytes or cycles; they stay under
--shape=mpw:

    a tested `&`       MPW: AND #k / TAY / BEQ            default: AND #k / BEQ
                       (ledger CG-acc-andtest)
    unsigned `>`,`<=`  MPW: LDA l / CMP r / BEQ / BCC     default: the operands exchanged, one
                       (ledger CG-acc-ugt)                branch
    `|` of a computed  MPW: <r> / PHA / <l> / PLX /       default: <r> / STA t / <l> / ORA t
    right operand          STX T / ORA T  (CG-acc-orpush)

An inline(code, address) call stores _toolErr under --shape=mpw only, as in the stack generator.
`cciigs --gen=stack` keeps the stack generator for every function (libcg's own default, and
pciigs's, is still the stack generator).  A function that accesses an object through a volatile
type stays with the stack generator (CG-acc-fixes); with it, ledger CC-volatile-record: a
volatile (or const) written on a struct, union, enum or typeof specifier, before or after it, was
dropped, so such a function was not seen as volatile.

Checks: in the default shape every function of the fixture is from the accumulator generator, and
none of the three MPW forms appears; under --shape=mpw all three do; --gen=stack uses the stack
generator only; five ways of writing a volatile record or enum keep the function with the stack
generator; values in the simulator for the default shape, -O2 and --shape=mpw.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

FUNCS = """int gi;
unsigned gu;
char ca, cb;
int bit(int v) { if (v & 2) return 5; return 6; }
int ugt(unsigned v) { if (v > 3) return 7; return 8; }
int ule(unsigned v) { if (v <= 9) return 1; return 2; }
int orx(int p) { return ((p & 1) << 2) | ((p >> 1) & 3); }
int loop(int n) { int s = 0; while (n > 0) { s += n & 3; n--; } return s; }
int sw(int m) { switch (m) { case 1: return 10; case 2: return 20; case 3: return 30; } return 0; }
void store(int v) { ca = v; cb = ca | 1; gu = v > 0 ? v : 0; }
"""
CASES = []
for v in (0, 2, 3, 6, 0x7FFF, -2):
    CASES += [(f"bit({v})", 5 if v & 2 else 6)]
for v in (0, 3, 4, 9, 10, 0xFFFF):
    CASES += [(f"ugt({v}u)", 7 if v > 3 else 8), (f"ule({v}u)", 1 if v <= 9 else 2)]
for p in (0, 1, 2, 5, 7, 0x7F):
    CASES += [(f"orx({p})", ((p & 1) << 2) | ((p >> 1) & 3))]
for n in (0, 1, 5, 9):
    CASES += [(f"loop({n})", sum(k & 3 for k in range(1, n + 1)))]
for m in (0, 1, 2, 3, 4):
    CASES += [(f"sw({m})", {1: 10, 2: 20, 3: 30}.get(m, 0))]
for v in (5, -3, 0x41):
    ch = (v & 0xFF) - 256 if v & 0x80 else v & 0xFF
    CASES += [(f"(store({v}), ca)", ch), (f"(store({v}), cb)", ch | 1),
              (f"(store({v}), gu)", v if v > 0 else 0)]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned guard = 0x1234;\n" +
       "".join(f"    o[{i}] = (unsigned)({c});\n" for i, (c, _) in enumerate(CASES)) +
       f"    o[{len(CASES)}] = guard;\n}}\n")
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))
NAMES = ("bit", "ugt", "ule", "orx", "loop", "sw", "store")


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def code(block):
    return [ln.split(";")[0].strip() for ln in block.splitlines()
            if ln.startswith(" ") and ln.split(";")[0].strip()]


def andtay(f):
    c = code(f)
    return any(c[i].startswith("AND #") and c[i + 1] == "TAY" for i in range(len(c) - 1))


def ugt_pair(f):
    c = code(f)
    return any(c[i].startswith("BEQ ") and c[i + 1].startswith(("BCC ", "BCS "))
               for i in range(len(c) - 1))


def orpush(f):
    return re.search(r"PHA\s.*?PLX\s+STX \$[0-9A-F]{2}\s+ORA \$", f, re.S) is not None


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "d.c"), os.path.join(td, "d.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        out = {}
        for shape, opts in (("default", []), ("mpw", ["--shape=mpw"])):
            r = subprocess.run([cc, "-S", "--std=c89"] + opts + ["-o", s, c],
                               capture_output=True, text=True)
            t = open(s).read() if r.returncode == 0 else ""
            out[shape] = {n: func(t, n) for n in NAMES}
        d, m = out["default"], out["mpw"]
        check("default shape: every function from the accumulator generator",
              all("(accumulator generator)" in d[n] for n in NAMES),
              [n for n in NAMES if "(accumulator generator)" not in d[n]])
        check("default shape: a tested & is AND / branch (no TAY)",
              d["bit"] and not andtay(d["bit"]), code(d["bit"]))
        check("default shape: unsigned > and <= branch once (no BEQ / BCC pair)",
              d["ugt"] and d["ule"] and not ugt_pair(d["ugt"]) and not ugt_pair(d["ule"]),
              (code(d["ugt"]), code(d["ule"])))
        check("default shape: | of a computed operand through a scratch word (no PHA / PLX)",
              d["orx"] and not orpush(d["orx"]), code(d["orx"]))
        check("--shape=mpw: AND / TAY, BEQ / BCC and PHA ... PLX / STX / ORA as before",
              andtay(m["bit"]) and ugt_pair(m["ugt"]) and orpush(m["orx"]),
              (andtay(m["bit"]), ugt_pair(m["ugt"]), orpush(m["orx"])))
        r = subprocess.run([cc, "-S", "--std=c89", "--gen=stack", "-o", s, c],
                           capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else "(accumulator generator)"
        check("--gen=stack: no function from the accumulator generator",
              "(accumulator generator)" not in t and "--- Function: bit" in t)

        # Ledger CC-volatile-record: each way of writing a volatile record is
        # volatile, so its function is left to the stack generator.
        for decl in ("volatile struct { int a, b; } vs;",
                     "struct S { int a, b; }; volatile struct S vs;",
                     "struct S { int a, b; } volatile vs;",
                     "typedef struct { int a, b; } T; volatile T vs;",
                     "enum E { X, Y } volatile ve; struct { int a, b; } vs; int z(void) { return ve; }"):
            src = decl + "\nint p7(void) { vs.b = 3; return vs.b + vs.b; }\n"
            open(c, "w", encoding="ascii", newline="\n").write(src)
            r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c], capture_output=True, text=True)
            t = open(s).read() if r.returncode == 0 else ""
            name = "z" if "ve;" in decl else "p7"
            fb = func(t, name)
            check(f"volatile record `{decl[:44]}`: {name} from the stack generator",
                  fb != "" and "(accumulator generator)" not in fb, r.stderr.strip()[:200])

    case = {"name": "acc_default_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default shape"), ("-O2", "-O2"), ("--shape=mpw", "MPW shape")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
