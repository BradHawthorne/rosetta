#!/usr/bin/env python3
"""-ffixed programs that keep `float` and `double` in variables, run to their values.

Burn-down RT-10.  libcg widens a stored float to the on-stack compute format
with ~S2X/~D2X and narrows it back with ~X2S/~X2D (gen.c, the float<->float
conversion case).  rt.s supplies all four; rt_fixed.s supplied none, so any
-ffixed program that stored a float or double in a variable failed to link.

The fixed storage formats these cases pin:
  * float  (4 bytes): the 16.16 value itself, little-endian (fraction word,
    then integer word) -- the first four bytes of the 10-byte compute slot;
  * double (8 bytes): the same 16.16 value in the low four bytes, zero in the
    high four, mirroring the slot's zero padding.
"""
import sys
import test_builtin_values as values

O = "static volatile unsigned long *o;\n"


def fcase(name, body, asserts):
    return {"name": name, "lang": "c", "runtime": True,
            "src": O + "void main(void) { o = (volatile unsigned long *)VH_RESULT;\n" + body + "\n}",
            "asserts": asserts}


values.CASES = [
    # store then load a float local, compute with it
    fcase("fixed_float_store_load",
          "float f; f = 2.5f; o[0] = (long)(f * 2.0f);",
          [(values.RES, 32, 5)]),
    # a negative double through its 8-byte storage
    fcase("fixed_double_store_load",
          "double d; d = -1.25; o[0] = (long)(d * 4.0);",
          [(values.RES, 32, -5)]),
    # the float storage format is the 16.16 value
    fcase("fixed_float_storage_bits",
          "float f; f = 1.5f; o[0] = *(unsigned long *)&f;",
          [(values.RES, 32, 0x00018000)]),
    # the double storage format: 16.16 in the low four bytes, zero above
    fcase("fixed_double_storage_bits",
          "double d; unsigned long *p; d = -0.5; p = (unsigned long *)&d; o[0] = p[0]; o[1] = p[1];",
          [(values.RES, 32, 0xFFFF8000), (values.RES + 0x04, 32, 0)]),
    # float -> double (widen to the slot, narrow to double storage)
    fcase("fixed_float_to_double",
          "float f; double d; f = 0.75f; d = f; o[0] = (long)(d * 8.0);",
          [(values.RES, 32, 6)]),
    # double -> float
    fcase("fixed_double_to_float",
          "double d; float f; d = 3.25; f = d; o[0] = (long)(f * 4.0f);",
          [(values.RES, 32, 13)]),
    # a float array written and read element by element
    fcase("fixed_float_array",
          "float a[3]; int i; for (i = 0; i < 3; i++) a[i] = (float)i * 0.5f;"
          " o[0] = (long)((a[0] + a[1] + a[2]) * 4.0f);",
          [(values.RES, 32, 6)]),
]
original_sh = values.vh._sh


def fixed_sh(args):
    if args[0] == values.vh.CC:
        args = args[:1] + ["-ffixed"] + args[1:]
    return original_sh(args)


values.vh._sh = fixed_sh


if __name__ == "__main__":
    sys.exit(values.main())
