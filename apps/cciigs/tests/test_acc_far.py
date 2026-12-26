#!/usr/bin/env python3
"""The accumulator generator addresses a __far global long, for loads and stores.  Ledger CG-acc-far.

A __far global (the front end marks its loads, stores and address with n->s) must be read and
written with long addressing: it need not be in the data bank.  The accumulator generator did
that for a word load only.  A long load or store and a word or char store went absolute, through
whatever bank B held:

    extern __far long g;   long f(void) { return g; }     LDA g+2 / TAX / LDA g
                           void s(long v) { g = v; }      STA g+2 / STA g

The stack generator was right (LDA >g+2 ...).  The place of a global now carries the mark, and
every load and store of it is long.  A __far global is far before the MPW near list
(~globals), as in the stack generator.

Checks:
  - with --gen=acc, every function of the fixture is from the accumulator generator, and every
    instruction that names a __far global is long-addressed (`>`);
  - values in the simulator with the data bank register set to $01 around the calls (the
    globals are in bank $00), for the default, -O2, --gen=acc, --shape=mpw and --gen=stack:
    an absolute access reads or writes bank $01, which the run refuses.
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

FUNCS = """__far long fg;
__far int fw;
__far unsigned char fc;
__far struct P { int a; long b; } fp;
long rl(void) { return fg; }
void sl(long v) { fg = v; }
int rw(void) { return fw; }
void sw(int v) { fw = v; }
void sc(int v) { fc = (unsigned char)v; }
int rc(void) { return fc; }
void sp(int a, long b) { fp.a = a; fp.b = b; }
long rp(void) { return fp.b + fp.a; }
void bump(void) { fw++; fg += 3; }
"""
NAMES = ("rl", "sl", "rw", "sw", "sc", "rc", "sp", "rp", "bump")
# The same functions on globals another unit defines (Apple's rule makes those absolute).
EXTERN = FUNCS.replace("__far long fg;", "extern __far long fg;") \
              .replace("__far int fw;", "extern __far int fw;") \
              .replace("__far unsigned char fc;", "extern __far unsigned char fc;") \
              .replace("__far struct P { int a; long b; } fp;",
                       "struct P { int a; long b; };\nextern __far struct P fp;")
FAR = ("fg", "fw", "fc", "fp")

VAL = (FUNCS + "void main(void) {\n"
       "    unsigned long *o = (unsigned long *)0x14000;\n"
       "    long r1, r2, r3; int w1, w2, c1;\n"
       "    asm {\n        pea 0x0101\n        plb\n        plb\n    }\n"
       "    sl(0x12345678L); sw(-7); sc(0x1C3); sp(40, 100000L);\n"
       "    bump();\n"
       "    r1 = rl(); w1 = rw(); c1 = rc(); r2 = rp(); r3 = fg;\n"
       "    w2 = fw;\n"
       "    asm {\n        pea 0x0000\n        plb\n        plb\n    }\n"
       "    o[0] = (unsigned long)r1; o[1] = (unsigned long)(long)w1; o[2] = (unsigned long)c1;\n"
       "    o[3] = (unsigned long)r2; o[4] = (unsigned long)r3; o[5] = (unsigned long)(long)w2;\n"
       "    o[6] = 0x1234;\n}\n")
EXPECT = [0x12345678 + 3, -6, 0xC3, 100040, 0x12345678 + 3, -6, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFFFFFF) for i, v in enumerate(EXPECT)]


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
        c, s = os.path.join(td, "f.c"), os.path.join(td, "f.s")
        for src, flags, label in ((FUNCS, ["--gen=acc"], "--gen=acc"),
                                  (FUNCS, ["--shape=mpw"], "--shape=mpw"),
                                  (EXTERN, ["--gen=acc"], "extern, --gen=acc"),
                                  (EXTERN, ["--shape=mpw"], "extern, --shape=mpw"),
                                  (EXTERN, ["--gen=stack"], "extern, --gen=stack")):
            open(c, "w", encoding="ascii", newline="\n").write(src)
            r = subprocess.run([cc, "-S", "-o", s, c] + flags, capture_output=True, text=True)
            t = open(s).read() if r.returncode == 0 else ""
            if "stack" not in label:
                missing = [n for n in NAMES if "(accumulator generator)" not in func(t, n)]
                check(f"{label}: every function from the accumulator generator", not missing,
                      (missing, sorted({ln.strip() for ln in t.splitlines()
                                        if "accumulator generator:" in ln})))
            near = [ln.strip() for n in NAMES for ln in func(t, n).splitlines()
                    if re.match(r"\s+(?!PEA)[A-Z]{3}\s", ln) and     # PEA ^g / PEA g: an address
                    re.search(r"(?<![>#^\w])(%s)\b" % "|".join(FAR), ln)]
            check(f"{label}: every access to a __far global is long", not near, near)

    case = {"name": "acc_far_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, B=$01, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation|FAIL", ln))[:1500])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
