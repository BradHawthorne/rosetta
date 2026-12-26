#!/usr/bin/env python3
"""Opus 5.6 audit (v3.0.1) cciigs regressions.

 6  the result type of << and >> is the promoted left operand, not the common
    type with the shift count: '-10 >> 2UL' is negative.
 7  a char parameter passed on after 'c &= 0x7F' must not carry a stale high
    byte in the stack generator.
14  'unsigned short(unsigned' must not crash and 'n(struct{return' must not
    loop; both report a syntax error and exit non-zero quickly.

usage: test_opus_cciigs.py --cc PATH --as PATH --ln PATH --sim PATH --rt PATH
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

fails = 0


def check(label, ok, detail=""):
    global fails
    fails += not ok
    print(("PASS " if ok else "FAIL ") + label + ("" if ok else "  " + str(detail)))


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


CASES = [
    ("(-10 >> 2UL)", s16(-10 >> 2)),
    ("(-10 >> 2L)", s16(-10 >> 2)),
    ("(-1000 >> 3UL)", s16(-1000 >> 3)),
    ("(-32768 >> 1UL)", s16(-32768 >> 1)),
    ("((unsigned)-10 >> 2UL) == 0x3FFD", 1),
    ("(-10L >> 2U) == -3L", 1),
    ("(0x80000000UL >> 4U) == 0x08000000UL", 1),
    ("(-8L >> 1UL) == -4L", 1),
    ("((int)-10 << 1UL)", s16(-20)),
    ("sizeof(-10 >> 2UL) == 2", 1),
    ("sizeof(-10L >> 2U) == 4", 1),
    ("((-10 >> 2UL) < 0)", 1),
]
FUNCS = r"""
int show(int v) { return v; }
int f(char c) { int t; c &= 0x7F; t = show(c); return t; }
int g(char c) { c &= 0x7F; return show(c); }
int h(unsigned char c) { c &= 0x7F; return show(c); }
int k(char c) { c |= 0; return show(c); }
"""
CASES += [
    ("f((char)0xC1)", 0x41),
    ("g((char)0xC1)", 0x41),
    ("h((unsigned char)0xC1)", 0x41),
    ("f((char)0x41)", 0x41),
    ("g((char)0x81)", 0x01),
    ("k((char)0xC1)", s16(0xFFC1)),
]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned guard = 0x1234;\n" +
       "".join("    o[%d] = (unsigned)(%s);\n" % (i, c) for i, (c, _) in enumerate(CASES)) +
       "    o[%d] = guard;\n}\n" % len(CASES))
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    case = {"name": "opus_cciigs_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--gen=stack", "stack generator"), ("--gen=acc", "accumulator generator"),
                       (None, "default generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check("6/7 shift types and char parameters (%s)" % label, bool(ok), str(log)[-600:])

    with tempfile.TemporaryDirectory() as td:
        for name, text in (("crash.c", "unsigned short(unsigned\n"),
                           ("hang.c", "n(struct{return\n")):
            src = os.path.join(td, name)
            open(src, "w").write(text)
            try:
                r = subprocess.run([cc, "-S", "-o", os.path.join(td, name + ".s"), src],
                                   capture_output=True, text=True, errors="replace", timeout=10)
                rc = r.returncode
                err = r.stderr
            except subprocess.TimeoutExpired:
                rc, err = "timeout", ""
            check("14 %s fails quickly with a syntax error" % text.strip(),
                  isinstance(rc, int) and rc != 0 and rc < 128 and "error" in err,
                  (rc, err[-200:], err.count("\n")))
    print("failures:", fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
