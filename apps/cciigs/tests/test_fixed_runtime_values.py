#!/usr/bin/env python3
"""-ffixed C programs that use the INTEGER runtime, linked against rt_fixed.omf alone.

rt_fixed.omf is documented as the drop-in replacement for rt.omf under
-ffixed, and the value harness (like any user) links exactly one runtime
object.  It only carried the 25 float routines, so a -ffixed program doing
32-bit multiply/divide, 64-bit arithmetic or a variable shift -- ~MUL32,
~DIV32, ~MOD32, ~MUL64, ~DIV64, ~SHL32, ~LSHR32 ... all in rt.s -- failed to
link.  The fix splits rt.s into the shared integer/string/IO runtime and the
SANE float layer; both runtimes assemble the shared part, so neither lacks it.

Every case mixes integer runtime calls with a float operation, so it needs
BOTH halves of the fixed runtime.  Values are computed in Python below.

Results go to bank $01 ($01:4000), OUTSIDE the program image.  The harness loads
the image at $00:2000, and with the shared runtime the image now spans past
$4000: results written at $00:4000 overwrite runtime code and data, and a later
float routine reads the damage (measured: the 64-bit case read 0x89ED0000 for 4).
"""
import sys
import test_builtin_values as values

O = "static volatile unsigned long *o;\n"


def fcase(name, body, asserts):
    return {"name": name, "lang": "c", "runtime": True,
            "src": O + "void main(void) { o = (volatile unsigned long *)0x14000L;\n" + body + "\n}",
            "asserts": asserts}


_Y = 0x12345678 * 16 + 5           # 0x123456785
values.CASES = [
    # 32-bit multiply, divide and modulo (~MUL32 ~DIV32 ~MOD32), plus a float op
    fcase("fixed_rt_long_muldiv",
          "volatile long a; volatile long b; float f;"
          " a = 100000L; b = 7L; f = 1.5f;"
          " o[0] = a * b; o[1] = a / b; o[2] = a % b; o[3] = (long)(f * 4.0f);",
          [(0x14000, 32, 700000), (0x14004, 32, 100000 // 7), (0x14008, 32, 100000 % 7),
           (0x1400C, 32, 6)]),
    # 64-bit multiply, divide and modulo (~MUL64 ~DIV64 ~MOD64)
    fcase("fixed_rt_longlong",
          "volatile long long x; long long y; long long q; long long r; float f;"
          " x = 0x12345678LL; y = x * 16LL + 5LL; q = y / 7LL; r = y % 7LL; f = 0.5f;"
          " o[0] = (unsigned long)(y >> 32); o[1] = (unsigned long)y;"
          " o[2] = (unsigned long)q; o[3] = (unsigned long)r; o[4] = (long)(f * 8.0f);",
          [(0x14000, 32, _Y >> 32), (0x14004, 32, _Y & 0xFFFFFFFF),
           (0x14008, 32, (_Y // 7) & 0xFFFFFFFF), (0x1400C, 32, _Y % 7), (0x14010, 32, 4)]),
    # variable 32-bit shifts (~SHL32 ~LSHR32 ~ASHR32)
    fcase("fixed_rt_long_shifts",
          "volatile unsigned long u; volatile long s; volatile int k; float f;"
          " u = 0x80000001UL; s = -64L; k = 3; f = 2.25f;"
          " o[0] = u >> k; o[1] = u << k; o[2] = (unsigned long)(s >> k); o[3] = (long)(f * 4.0f);",
          [(0x14000, 32, 0x80000001 >> 3), (0x14004, 32, (0x80000001 << 3) & 0xFFFFFFFF),
           (0x14008, 32, (-64 >> 3) & 0xFFFFFFFF), (0x1400C, 32, 9)]),
    # a float result feeding 32-bit integer arithmetic (~ITOF ~FMUL ~FTOL, then ~MUL32 ~DIV32)
    fcase("fixed_rt_float_into_long",
          "volatile int k; float f; long t;"
          " k = 3; f = 2.5f; t = (long)(f * (float)k); o[0] = t * 100000L / 7L;",
          [(0x14000, 32, 7 * 100000 // 7)]),
]
original_sh = values.vh._sh


def fixed_sh(args):
    if args[0] == values.vh.CC:
        args = args[:1] + ["-ffixed"] + args[1:]
    return original_sh(args)


values.vh._sh = fixed_sh


if __name__ == "__main__":
    sys.exit(values.main())
