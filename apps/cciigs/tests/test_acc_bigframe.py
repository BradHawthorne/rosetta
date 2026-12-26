#!/usr/bin/env python3
"""The accumulator generator: locals that do not fit in the direct page.  Ledger CG-acc-bigframe.

The generator keeps the whole frame in the direct page: arguments, declared locals and scratch
words, at most $E0 bytes.  A function with larger locals -- NuMustang checksum.c's `main`, about
600 bytes of arrays -- was declined ("arguments and frame exceed the direct page") and came from
the stack generator.

Now, when the frame does not fit, the largest locals the function only addresses (never loads or
stores by name, never names in asm) go on the stack below the direct page, until the rest fits.
Their address is the direct-page register plus a (negative) offset in bank 0, and they are read and
written through a pointer, like any memory.  The exit adds their size back to the stack pointer.

Checks: every function of the fixture is from the accumulator generator; values in the simulator
for the default shape, -O2, --shape=mpw and --gen=stack:
  - a 300-byte array filled and summed by a variable index, with near scalars beside it;
  - constant-index elements of a far array (read and written);
  - fields of a large struct on either side of a 290-byte member;
  - a far array's address passed to a function;
  - two far arrays of 300 bytes each (checksum.c's shape: arrays and loop counters);
  - recursion through a function with a far array (each call's frame is its own; the stack
    pointer comes back);
  - a long local beside the far arrays.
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

FUNCS = """struct S { int a; char pad[290]; long z; int b; };
unsigned sumb(unsigned char *p, int n) { unsigned s = 0; int i; for (i = 0; i < n; i++) s += p[i]; return s; }
unsigned big1(int n) {
    unsigned char buf[300];
    int i; unsigned s = 0;
    for (i = 0; i < n; i++) buf[i] = (unsigned char)(i * 7);
    for (i = 0; i < n; i++) s += buf[i];
    return s;
}
int big2(void) {
    int w[150];
    w[0] = 11; w[149] = 22; w[75] = w[0] + w[149];
    return w[75] * 2 + w[0];
}
long big3(int k) {
    struct S s;
    s.a = k; s.z = 100000L + k; s.b = k + 1; s.pad[289] = 5;
    return s.z + s.a + s.b + s.pad[289];
}
unsigned big4(void) {
    unsigned char buf[300];
    int i;
    for (i = 0; i < 300; i++) buf[i] = (unsigned char)i;
    return sumb(buf, 300);
}
unsigned big5(void) {
    unsigned char a[300], b[300];
    int x, y;
    long t = 0;
    for (x = 0; x < 300; x++) { a[x] = (unsigned char)(x + 1); b[x] = (unsigned char)(x * 3); }
    for (y = 0; y < 300; y++) t += a[y] ^ b[299 - y];
    return (unsigned)(t + a[0] + b[299]);
}
unsigned rec(int n) {
    unsigned char buf[240];
    int i;
    if (n == 0) return 1;
    for (i = 0; i < 240; i++) buf[i] = (unsigned char)(n + i);
    return rec(n - 1) + buf[0] + buf[239];
}
"""
NAMES = ("big1", "big2", "big3", "big4", "big5", "rec")


def ref():
    big1 = lambda n: sum((i * 7) & 0xFF for i in range(n)) & 0xFFFF
    big2 = (11 + 22) * 2 + 11
    big3 = lambda k: 100000 + k + k + (k + 1) + 5
    big4 = sum(i & 0xFF for i in range(300)) & 0xFFFF
    a = [(x + 1) & 0xFF for x in range(300)]
    b = [(x * 3) & 0xFF for x in range(300)]
    big5 = (sum(a[y] ^ b[299 - y] for y in range(300)) + a[0] + b[299]) & 0xFFFF

    def rec(n):
        if n == 0:
            return 1
        return (rec(n - 1) + (n & 0xFF) + ((n + 239) & 0xFF)) & 0xFFFF
    return [("big1(300)", big1(300)), ("big1(9)", big1(9)), ("big2()", big2),
            ("big3(7)", big3(7)), ("big3(-40)", big3(-40) & 0xFFFFFFFF), ("big4()", big4),
            ("big5()", big5), ("rec(5)", rec(5))]


CASES = ref()
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned long guard = 0x1234;\n" +
       "".join(f"    o[{i}] = (unsigned long)({c});\n" for i, (c, _) in enumerate(CASES)) +
       f"    o[{len(CASES)}] = guard;\n}}\n")
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "b.c"), os.path.join(td, "b.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        missing = [n for n in NAMES if "(accumulator generator)" not in func(t, n)]
        check("every function from the accumulator generator", not missing,
              (missing, sorted({ln.strip() for ln in t.splitlines() if "accumulator generator:" in ln})))

    case = {"name": "acc_bigframe_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default shape"), ("-O2", "-O2"), ("--shape=mpw", "MPW shape"),
                       ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines() if "MISMATCH" in ln or "REFUSED" in ln
                        or "violation" in ln.lower())[:2000])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
