#!/usr/bin/env python3
"""MPW IIGS C's loop layout under --shape=mpw: the test after the body.  Ledger CC-mpw-loop.

Apple's FOLDERPRIV synchronize, `for(i = 4; i != 0; --i) { if(...) break; }`:

    LDA #$0004 / STA $EC          init
    BRA test
  body:  ...                       the body (its break: BRA end)
  step:  DEC $EC
  test:  LDA $EC / CMP #$0000 / BNE body
  end:

cciigs tested at the top (LDA / CMP / BEQ end, the body, the step, BRA back): a branch more per
iteration.  Under --shape=mpw a while or for loop with a condition is now laid out as MPW did:
a branch to the test, the body, the step, the test branching back to the body while true.  A
`continue` goes to the step (for) or the test (while).  do-while is unchanged.  Since ledger
CC-loop-rotate the default shape lays loops out the same way.

Checks: synchronize's shape as an instruction sequence; values in the simulator in both shapes
(for with break and continue, while, a loop that runs zero times, nested loops).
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
int sumodd(int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++) {
        if (!(i & 1)) continue;
        s += i;
    }
    return s;
}
int halve(int n)
{
    int c = 0;
    while (n > 1) { n = n >> 1; c++; }
    return c;
}
int grid(int a, int b)
{
    int i, j, t = 0;
    for (i = 0; i < a; i++)
        for (j = 0; j < b; j++)
            t += i + j;
    return t;
}
"""
CASES = [("find(9)", 3), ("find(5)", 0), ("find(11)", 4), ("sumodd(10)", 25), ("sumodd(0)", 0),
         ("halve(100)", 6), ("halve(1)", 0), ("grid(3, 4)", 30), ("grid(0, 4)", 0)]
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
        r = subprocess.run([cc, "-S", "--std=c89", "--shape=mpw", "-o", s, c],
                           capture_output=True, text=True)
        text = open(s).read() if r.returncode == 0 else ""
        f = ins(func(text, "find"))
        # init, BRA test, body..., step DEC, test LDA/CMP #$0000/BNE body
        try:
            k = f.index("LDA #$0004")
            bra = f[k + 2]
            dec = next(i for i, x in enumerate(f) if x.startswith("DEC "))
            tail = f[dec + 1:dec + 5]
            ok = (bra.startswith("BRA ") and tail[0] == bra.split()[1] + ":" and
                  tail[1].startswith("LDA ") and tail[2] == "CMP #$0000" and
                  tail[3].startswith("BNE "))
        except (ValueError, StopIteration, IndexError):
            ok = False
        check("find: init / BRA test / body / DEC / test: LDA / CMP #$0000 / BNE body", ok, f)
        # Ledger CC-loop-rotate: the default shape now tests at the bottom too; its own test,
        # cciigs_loop_rotate, checks that layout.

    case = {"name": "mpw_loop_values", "lang": "c", "runtime": True, "load": 0x2000,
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
