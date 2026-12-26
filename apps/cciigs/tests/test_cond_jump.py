#!/usr/bin/env python3
"""&& and || in a condition jump; they make no 0 or 1 to test again.  Ledger CC-cond-jump.

Apple's FOLDERPRIV setup_controls:

    if(privParms.flags & setOwnerName && privParms.ownerName.out->bufString.length == 0)

    LDA >privParms / AND #$0002 / TAY / BEQ else / ... LDA [$F2],Y / CMP #$0000 / BNE else

cciigs compiled an if, while, for or do condition as a value: `a && b` made 1 or 0 (LDA #$0001 /
BRA / LDA #$0000) and the statement tested that again (TAX / BEQ), 9 bytes and two branches
more.  Now a condition jumps: `a && b` jumps to the false target from either side, `a || b` to
the true target from either side, nested to any depth; each leaf is tested as before.  The value
of && and || outside a condition is unchanged; `!a` in a condition tests a the other way.  Both shapes.

Checks: no 0/1 made for && and || in if, while, for and do, with either generator; values in
the simulator in both shapes over nested && / || / ! combinations and side effects that
short-circuit must skip.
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

FUNCS = """int x, y, z, n;
int bump(int v) { n++; return v; }
int c_and(void) { if (x == 1 && y == 0) return 5; return 6; }
int c_or(void) { if (x == 1 || y == 0) return 5; return 6; }
int c_mix(void) { if ((x && y) || (z && !x)) return 5; else return 6; }
int c_nest(void) { if (x && (y || z) && !(x == y)) return 5; return 6; }
int c_bits(void) { if (x & 2 && y == 0) return 5; return 6; }
int c_skip(void) { n = 0; if (bump(x) && bump(y)) n += 10; if (bump(x) || bump(y)) n += 100; return n; }
int w_and(void) { int c = 0; while (x > 0 && y > 0) { x--; y--; c++; } return c; }
int f_or(void) { int i, c = 0; for (i = 0; i < 5 || x > 0; i++) { if (x > 0) x--; c++; } return c; }
int d_and(void) { int c = 0; do { c++; x--; } while (x > 0 && c < 3); return c; }
int v_and(void) { return (x && y) + (x || y) * 2; }
"""
CASES = []
for xv, yv, zv in ((0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 1), (2, 0, 1), (3, 3, 1)):
    st = f"x = {xv}, y = {yv}, z = {zv}, "
    a = 5 if (xv == 1 and yv == 0) else 6
    o = 5 if (xv == 1 or yv == 0) else 6
    m = 5 if ((xv and yv) or (zv and not xv)) else 6
    ne = 5 if (xv and (yv or zv) and not (xv == yv)) else 6
    b = 5 if (xv & 2 and yv == 0) else 6
    k = 1 + (1 if xv else 0)                    # bump(x) && bump(y): bump(y) only when x
    k += 10 if (xv and yv) else 0
    k += 1 + (0 if xv else 1)                   # bump(x) || bump(y): bump(y) only when !x
    k += 100 if (xv or yv) else 0
    w = min(xv, yv) if xv > 0 and yv > 0 else 0
    fo = max(5, xv)
    dc = min(max(xv, 1), 3) if xv > 0 else 1
    va = (1 if (xv and yv) else 0) + (1 if (xv or yv) else 0) * 2
    CASES += [(f"({st}c_and())", a), (f"({st}c_or())", o), (f"({st}c_mix())", m),
              (f"({st}c_nest())", ne), (f"({st}c_bits())", b), (f"({st}c_skip())", k),
              (f"({st}w_and())", w), (f"({st}f_or())", fo), (f"({st}d_and())", dc),
              (f"({st}v_and())", va)]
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


# a 0 or 1 made and then tested: the accumulator generator's LDA #$0001 / BRA, or the stack
# generator's PEA #$0001 / BRA.
MADE = re.compile(r"(LDA|PEA) #\$000[01]\s+BRA ")


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "j.c"), os.path.join(td, "j.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        for opts, label in ((["--shape=mpw"], "MPW shape"), ([], "default shape")):
            r = subprocess.run([cc, "-S", "--std=c89", *opts, "-o", s, c],
                               capture_output=True, text=True)
            t = open(s).read() if r.returncode == 0 else ""
            for name in ("c_and", "c_or", "c_mix", "c_nest", "c_bits", "w_and", "f_or",
                         "d_and"):
                f = func(t, name)
                check(f"{label}, {name}: the condition jumps, no 0/1 made",
                      bool(f) and not MADE.search(f), f[-700:])
            f = func(t, "v_and")
            check(f"{label}, v_and: && and || as values still make 0/1",
                  len(MADE.findall(f)) == 2, f[-700:])

    case = {"name": "cond_jump_values", "lang": "c", "runtime": True, "load": 0x2000,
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
