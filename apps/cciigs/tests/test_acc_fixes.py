#!/usr/bin/env python3
"""Four miscompiles in the accumulator generator, and volatile objects.  Ledger CG-acc-fixes.

Run under the default shape, the value harness found these in the accumulator generator; each was
there under --shape=mpw all along, where nothing exercised it:

  1. `y = x; x++; z = x;` stored the OLD x into z.  A store leaves its value in A, so the next
     statement that loads the stored place uses A (acc_kept); x++ done in place (INC on the
     variable) or a zero stored with STZ leaves no such value.  (cg10_reload_across_rmw,
     adv_r1_preinc, adv_r1_prelong)
  2. `*(p - 1)` read p[1]: a PC_PXA with r set is pointer MINUS index; the generator added it,
     and let a long sum exchange its operands.  (ptr_sub)
  3. `p = (long *)&p; *p = 0x12345678L;` stored the low word into p itself, then the high word
     through the changed p.  A long stored through a pointer local whose own address is taken
     goes through a copy of the pointer.  (kalias_cell)
  4. `*to++ = *from++` copied from[1] to to[1]: a store inside an expression whose old value
     waits below as the enclosing store's destination (or operand) was made first.  It now waits
     until that statement has been made, when the statement is a store or a call; otherwise the
     function is left to the stack generator.  (cc18_switch_labels, Duff's device)

And a function that accesses a volatile object is left to the stack generator: this generator
reuses a value in A and merges loads, and every volatile access must happen (CG-05).

One front-end miscompile turned up with them, in both generators and in the compiler before this
work (ledger CC-assign-value): the value of an assignment whose left side has a side effect was
read back by evaluating the left side again, so `while ((*to++ = *from++) != 0)` advanced `to`
twice per character and `v = (a[i++] = 7)` incremented i twice.  C 6.5.16p3: the value is the
left operand's after the assignment, evaluated once.  The value is now kept in a frame slot (for
a bit-field, the unit's address is), as for a volatile left side (CC-09).

Checks: values in the simulator under --shape=mpw and in the default shape for each case; under
--shape=mpw the copy loop is from the accumulator generator and reads before it increments, and a
function with a volatile object is from the stack generator.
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

FUNCS = r"""int r[8];
long lr;
char src[20], dst[20];
void fp(int x) { int y, z; y = x; x++; z = x; r[0] = y; r[1] = z; }
void fm(int x) { int y, z; y = x; x--; z = x; r[2] = y + z; }
void fz(int x) { int y; x = 9; y = x; x = 0; r[3] = y + x; }
long pl(long x) { long y; y = x; ++x; return y * 100 + x; }
int psub(int k) { int a[4]; int *p; a[0]=11; a[1]=22; a[2]=33; a[3]=44; p = a + 2;
                  return *(p - 1) * 100 + *(p - k); }
void self(void) { long *p; p = (long *)&p; *p = 0x12345678L; lr = *(long *)&p; }
void cp(char *to, char *from, int n) { do { *to++ = *from++; } while (--n > 0); }
int scp(char *to, char *from) { int n = 0; while ((*to++ = *from++) != 0) n++; return n; }
volatile int vg;
int vread(void) { vg = 5; return vg + vg; }
struct B { unsigned f : 4; unsigned g : 4; } bs[4];
int bfv(int i) { int v; v = (bs[i++].f = 3); return v * 16 + i; }
int aiv(int *a, int i) { int v; v = (a[i++] = 7); return v * 16 + i; }
"""
CASES = [("(fp(5), r[0])", 5), ("(fp(5), r[1])", 6), ("(fm(10), r[2])", 19),
         ("(fz(1), r[3])", 9), ("(int)pl(7L)", 708), ("psub(1)", 2222), ("psub(2)", 2211),
         ("(self(), (int)lr)", 0x5678), ("(self(), (int)(lr >> 16))", 0x1234),
         ("(cp(dst, src, 13), dst[0] + dst[12] * 256 + dst[13])", 1 + 13 * 256),
         ("(dst[5] = 0, scp(dst, src + 15))", 4), ("dst[3] * 256 + dst[4]", 19 * 256 + 0),
         ("vread()", 10), ("bfv(1)", 3 * 16 + 2), ("bs[1].f", 3), ("aiv(r, 2)", 7 * 16 + 3),
         ("r[2]", 7)]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    int i;\n    unsigned guard = 0x1234;\n"
       "    for (i = 0; i < 20; i++) src[i] = (char)(i + 1);\n    src[19] = 0;\n" +
       "".join(f"    o[{i}] = (unsigned)({c});\n" for i, (c, _) in enumerate(CASES)) +
       f"    o[{len(CASES)}] = guard;\n}}\n")
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))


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


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "f.c"), os.path.join(td, "f.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        f = func(t, "cp")
        k = code(f)
        rd = next((i for i, x in enumerate(k) if x.startswith("LDA [")), -1)
        inc = next((i for i, x in enumerate(k) if x.startswith("INC ")), -1)
        check("--shape=mpw: cp from the accumulator generator, the copy before the increments",
              "(accumulator generator)" in f and 0 <= rd < inc, k)
        check("--shape=mpw: a function with a volatile object is from the stack generator",
              func(t, "vread") != "" and "(accumulator generator)" not in func(t, "vread"),
              func(t, "vread")[:200])

    case = {"name": "acc_fixes_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "MPW shape"), (None, "default shape")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
