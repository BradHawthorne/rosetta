#!/usr/bin/env python3
"""The default shape tests a while or for loop after its body.  Ledger CC-loop-rotate.

A loop tested at the top runs, every iteration, the test (a branch out, not taken) and a branch
back to the top (taken):

    top:   <test> / Bcc end
           <body> / <step>
           BRA top
    end:

Tested at the bottom (ledger CC-mpw-loop, until now only under --shape=mpw), an iteration runs
the test and one taken branch back to the body; the BRA to the test runs once, on entry:

           BRA test
    body:  <body> / <step>
    test:  <test> / Bcc body
    end:

The same instructions in the same bytes, one taken branch (3 cycles) fewer per iteration.  The
default shape now lays out a while and a for with a condition that way, with -g too: -g changes no
instruction (cciigs_source_locations).  do-while is unchanged (already tested at the bottom).

Checks: find and halve are laid out BRA test / body / test / branch back in the default shape,
with -O2 and with -g; values in the simulator for the default shape, -O2, -g and --shape=mpw
(break, continue, zero-trip loops, nested loops, && and || conditions).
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

FUNCS = """unsigned vals[5] = { 0, 3, 7, 9, 11 };
unsigned find(unsigned v)
{
    unsigned i;
    for (i = 4; i != 0; --i) {
        if (vals[i] == v)
            break;
    }
    return i;
}
int halve(int n)
{
    int c = 0;
    while (n > 1) { n = n >> 1; c++; }
    return c;
}
int sumodd(int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++) {
        if (!(i & 1)) continue;
        s += i;
    }
    return s;
}
int grid(int a, int b)
{
    int i, j, t = 0;
    for (i = 0; i < a; i++)
        for (j = 0; j < b; j++)
            t += i + j;
    return t;
}
int both(int a, int b)
{
    int n = 0;
    while (a > 0 && b > 0) { a--; b -= 2; n++; }
    while (a > 0 || b > 0) { a--; b--; n += 10; }
    return n;
}
int wcont(int n)
{
    int s = 0;
    while (n-- > 0) {
        if (n == 3) continue;
        s += n;
    }
    return s;
}
"""


def py_both(a, b):
    n = 0
    while a > 0 and b > 0:
        a, b, n = a - 1, b - 2, n + 1
    while a > 0 or b > 0:
        a, b, n = a - 1, b - 1, n + 10
    return n


CASES = [("find(9)", 3), ("find(5)", 0), ("find(11)", 4), ("halve(100)", 6), ("halve(1)", 0),
         ("halve(-4)", 0), ("sumodd(10)", 25), ("sumodd(0)", 0), ("grid(3, 4)", 30),
         ("grid(0, 4)", 0), ("grid(2, 0)", 0), ("both(3, 9)", py_both(3, 9)),
         ("both(0, 0)", 0), ("both(5, 1)", py_both(5, 1)), ("wcont(6)", 12), ("wcont(0)", 0)]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned guard = 0x1234;\n" +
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


def ins(block):
    out = []
    for ln in block.splitlines():
        code = ln.split(";")[0].rstrip()
        if not code.strip() or code.strip() == "ENDP":
            continue
        if not ln.startswith(" "):
            out.append(code.split()[0] + ":")         # a label
            rest = code.split(None, 1)[1:] if len(code.split()) > 1 else []
            out += [r.strip() for r in rest]
        else:
            out.append(code.strip())
    return out


def rotated(f, first):
    """After the instruction `first` (the loop's entry), a BRA to a label that comes after the
    body, and a branch back from the test to the label right after that BRA."""
    try:
        k = next(i for i, x in enumerate(f) if x.startswith(first))
        j = next(i for i in range(k + 1, len(f)) if f[i].startswith(("BRA ", "BRL ")))
        if any(x.startswith(("B", "JMP")) and x[:3] not in ("BIT",) and not x.endswith(":")
               for x in f[k + 1:j]):
            return False                    # a branch before the entry jump: tested at the top
        test = f.index(f[j].split()[1] + ":")
        body = f[j + 1]
        return (body.endswith(":") and test > j + 1 and
                any(x.split()[-1] + ":" == body for x in f[test + 1:test + 16]
                    if x[:1] == "B" and not x.endswith(":")))
    except (StopIteration, ValueError, IndexError):
        return False


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "l.c"), os.path.join(td, "l.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        for opts, label in (([], "default shape"), (["-O2"], "-O2"), (["-g"], "-g")):
            r = subprocess.run([cc, "-S", "--std=c89"] + opts + ["-o", s, c],
                               capture_output=True, text=True)
            t = open(s).read() if r.returncode == 0 else ""
            f = ins(func(t, "find"))
            check(f"{label}: find's for is BRA test / body / test / branch back",
                  rotated(f, "PEA #$0004") or rotated(f, "LDA #$0004"), f)
            f = ins(func(t, "halve"))
            check(f"{label}: halve's while is BRA test / body / test / branch back",
                  rotated(f, "STZ") or rotated(f, "PEA #$0000") or rotated(f, "LDA #$0000"), f)

    case = {"name": "loop_rotate_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default shape"), ("-O2", "-O2"), ("-g", "-g"),
                       ("--shape=mpw", "MPW shape")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
