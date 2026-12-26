#!/usr/bin/env python3
"""The accumulator generator: an array index scaled as a long; | & ^ of comparisons.
Ledgers CG-acc-index, CG-acc-condbit.

CG-acc-index.  `p[i]` with elements of 2^k bytes adds i << k to p.  A word index was shifted as a
word and then widened, so the sign came from the SHIFTED value and the bits shifted out were lost:
  - `&p[20000]` for an int pointer added $FFFF9C40 (-25536) instead of 40000;
  - `&p[20000]` for a long pointer added $3880 instead of $13880.
The index is now widened by its own sign first.  For 2-byte elements the high word is that sign
(signed) or the bit shifted out (unsigned); wider elements, and an index that is itself a long --
which the generator declined (NuMustang checksum.c: `data7FF[addr & 0xF]`, addr unsigned long)
-- shift the high word through a scratch word.

CG-acc-condbit.  A comparison used as an operand of | & ^ (checksum.c's CRC loop:
`((c & 0x10000) != 0) ^ (((1 << z) & t) != 0)`) declined the function; it is now its 0 or 1.

Checks: every function of the fixture is from the accumulator generator; values in the simulator
for the default shape, -O2, --shape=mpw and --gen=stack: addresses of far elements (computed, not
accessed), elements read and written through a long index, the comparisons, and the CRC-16 of a
short message by checksum.c's loop.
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

FUNCS = """unsigned msg[4];
unsigned short d7[16];
struct Q { long a, b; };
unsigned long aw(int i) { int *p = (int *)0x30000L; return (unsigned long)&p[i]; }
unsigned long au(unsigned i) { int *p = (int *)0x30000L; return (unsigned long)&p[i]; }
unsigned long al(int i) { long *p = (long *)0x30000L; return (unsigned long)&p[i]; }
unsigned long aq(int i) { struct Q *p = (struct Q *)0x30000L; return (unsigned long)&p[i]; }
unsigned long ax(unsigned long i) { unsigned short *p = (unsigned short *)0x30000L;
                                     return (unsigned long)&p[i]; }
unsigned long axl(long i) { long *p = (long *)0x30000L; return (unsigned long)&p[i]; }
unsigned fill(void) { unsigned long addr; unsigned s = 0;
    for (addr = 0x7FF0; addr <= 0x7FFF; addr++) d7[addr & 0xF] = (unsigned)(addr * 3);
    for (addr = 0x7FFA; addr <= 0x7FFF; addr++) s = s + d7[addr & 0xF];
    return s; }
int bx(int a, int b) { return (a < b) ^ (b != 3); }
int bo(int a, int b) { return (a == 1) | (b > a); }
int ba(int a, int b) { return (a != 0) & (b <= 2); }
int bt(int a, int b) { if ((a > 0) ^ (b > 0)) return 7; return 9; }
unsigned crc(int n) {
    unsigned long c = 0;
    unsigned t;
    int y, z;
    for (y = 0; y < n; y++) {
        t = msg[y];
        for (z = 0; z < 8; z++) {
            c = c << 1;
            if (((c & 0x10000) != 0) ^ (((1 << z) & t) != 0))
                c = c ^ 0x1021;
        }
    }
    return (unsigned)c;
}
"""
NAMES = ("aw", "au", "al", "aq", "ax", "axl", "fill", "bx", "bo", "ba", "bt", "crc")


def ref_crc(data):
    c = 0
    for t in data:
        for z in range(8):
            c = (c << 1) & 0xFFFFFFFF
            if ((c & 0x10000) != 0) ^ (((1 << z) & t) != 0):
                c ^= 0x1021
    return c & 0xFFFF


B = 0x30000
MSG = [0x41, 0x7E, 0x00, 0xC3]
CASES = [("aw(20000)", B + 40000), ("aw(-3)", B - 6), ("aw(16383)", B + 32766),
         ("au(40000u)", B + 80000), ("au(3u)", B + 6),
         ("al(20000)", B + 80000), ("al(-1)", B - 4),
         ("aq(9000)", B + 72000), ("aq(-2)", B - 16),
         ("ax(70000UL)", B + 140000), ("ax(5UL)", B + 10),
         ("axl(-70000L)", B - 280000), ("axl(1L)", B + 4),
         ("fill()", sum((a * 3) & 0xFFFF for a in range(0x7FFA, 0x8000)) & 0xFFFF)]
for a in (-1, 1, 3):           # each comparison both ways; the results stay
    for b in (0, 3, 5):         # inside the simulator's write window
        CASES += [(f"bx({a}, {b})", int(a < b) ^ int(b != 3)),
                  (f"bo({a}, {b})", int(a == 1) | int(b > a)),
                  (f"ba({a}, {b})", int(a != 0) & int(b <= 2)),
                  (f"bt({a}, {b})", 7 if (a > 0) ^ (b > 0) else 9)]
CASES += [("crc(4)", ref_crc(MSG)), ("crc(2)", ref_crc(MSG[:2]))]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned long guard = 0x1234;\n" +
       "".join(f"    msg[{i}] = {v};\n" for i, v in enumerate(MSG)) +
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
        c, s = os.path.join(td, "i.c"), os.path.join(td, "i.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "-o", s, c], capture_output=True, text=True)
        t = open(s).read() if r.returncode == 0 else ""
        missing = [n for n in NAMES if "(accumulator generator)" not in func(t, n)]
        check("every function from the accumulator generator", not missing,
              (missing, [ln.strip() for ln in t.splitlines() if "not covered" in ln]))

    case = {"name": "acc_index_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default shape"), ("-O2", "-O2"), ("--shape=mpw", "MPW shape"),
                       ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines() if "MISMATCH" in ln or "REFUSED" in ln))
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
