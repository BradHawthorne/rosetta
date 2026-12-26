#!/usr/bin/env python3
"""Static `float` and `double` initializers, run to their values in both float models.

A static object's initializer is compile-time data.  cciigs evaluated every
scalar initializer with the integer constant folder, so `static float g = 1.5f;`
stored the INTEGER 1 in the float's four bytes (and `static float h = 3;` stored
the integer 3, a denormal).  Locals were unaffected: they are stored at run time.

The storage formats pinned here (the same ones the load/store conversions use):
  * SANE (default): float is 4-byte IEEE single, double 8-byte IEEE double,
    little-endian;
  * -ffixed: float is the 16.16 value, little-endian (fraction word, then integer
    word); double is that 16.16 value in the low four bytes, zero above.

Every form of static storage is covered: file-scope (static and external), a
function-local static, an array of floats and a struct with a float member.

usage: test_static_float_init_values.py [--fixed] --cc ... --as ... --ln ... --sim ... --rt ...
"""
import sys
import test_builtin_values as values

FIXED = "--fixed" in sys.argv
if FIXED:
    sys.argv.remove("--fixed")

O = "static volatile unsigned long *o;\n"


def case(name, globals_src, body, asserts):
    return {"name": ("fixed_" if FIXED else "sane_") + name, "lang": "c", "runtime": True,
            "src": O + globals_src + "\nvoid main(void) { o = (volatile unsigned long *)VH_RESULT;\n"
                   + body + "\n}",
            "asserts": asserts}


# IEEE single 1.5 = 0x3FC00000; IEEE double 0.375 = 0x3FD80000_00000000.
# 16.16: 1.5 = 0x00018000; 0.375 = 0x00006000.
F15_BITS = 0x00018000 if FIXED else 0x3FC00000
D0375_LO, D0375_HI = (0x00006000, 0) if FIXED else (0, 0x3FD80000)

values.CASES = [
    case("file_static_float", "static float g = 1.5f;",
         "o[0] = (long)(g * 4.0f);", [(values.RES, 32, 6)]),
    case("file_static_float_bits", "static float g = 1.5f;",
         "o[0] = *(unsigned long *)&g;", [(values.RES, 32, F15_BITS)]),
    case("file_extern_float_negative", "float gf = -2.25f;",
         "o[0] = (long)(gf * 4.0f);", [(values.RES, 32, -9)]),
    case("file_double_fraction", "static double gd = 0.375;",
         "o[0] = (long)(gd * 8.0);", [(values.RES, 32, 3)]),
    case("file_double_bits", "static double gd = 0.375;",
         "unsigned long *p = (unsigned long *)&gd; o[0] = p[0]; o[1] = p[1];",
         [(values.RES, 32, D0375_LO), (values.RES + 0x04, 32, D0375_HI)]),
    case("local_static_float", "",
         "static float s = 2.5f; o[0] = (long)(s * 2.0f);", [(values.RES, 32, 5)]),
    case("static_double_constant_expr", "static double e = -(1.0 / 4.0);",
         "o[0] = (long)(e * 8.0);", [(values.RES, 32, -2)]),
    case("static_float_from_int", "static float h = 3;",
         "o[0] = (long)(h * 2.0f);", [(values.RES, 32, 6)]),
    case("static_float_array", "static float arr[3] = {0.5f, 1.5f, -1.0f};",
         "o[0] = (long)((arr[0] + arr[1] + arr[2]) * 2.0f);", [(values.RES, 32, 2)]),
    # (two stores, not a sum: a 32-bit integer add calls ~ADD32, which rt_fixed
    # lacks -- a separate runtime gap, recorded in GSNUX_R0_2026-10-15.md)
    case("static_struct_float_member", "static struct { int i; float f; } st = {7, 2.5f};",
         "o[0] = (long)(st.f * 2.0f); o[1] = st.i;", [(values.RES, 32, 5), (values.RES + 0x04, 32, 7)]),
    # a named float global is stored as single/double, so its load must widen:
    # loading the compute type read 10 bytes as an extended (a runtime store too)
    case("global_float_runtime_store_load", "float h;",
         "h = 2.5f; o[0] = (long)(h * 2.0f);", [(values.RES, 32, 5)]),
    case("static_float_compound_assign", "static float g = 1.5f;",
         "g += 0.5f; o[0] = (long)(g * 2.0f);", [(values.RES, 32, 4)]),
    # the same storage/compute rule for locals, which share the load paths
    case("local_float_store_load", "",
         "float f; f = 2.5f; o[0] = (long)(f * 2.0f);", [(values.RES, 32, 5)]),
    case("local_float_compound_assign", "",
         "float f; f = 2.5f; f += 0.5f; o[0] = (long)(f * 2.0f);", [(values.RES, 32, 6)]),
    case("local_double_store_load", "",
         "double d; d = -1.25; o[0] = (long)(d * 4.0);", [(values.RES, 32, -5)]),
    case("local_float_init_decl", "",
         "float f = 1.5f; double d = -0.25; o[0] = (long)(f * 4.0f); o[1] = (long)(d * 8.0);",
         [(values.RES, 32, 6), (values.RES + 0x04, 32, -2)]),
    case("local_float_array_init", "",
         "float a[3] = {0.5f, 1.5f, -1.0f}; o[0] = (long)((a[0] + a[1] + a[2]) * 2.0f);",
         [(values.RES, 32, 2)]),
    case("local_struct_float_member_init", "",
         "struct { float f; int i; } s = {2.5f, 7}; o[0] = (long)(s.f * 2.0f); o[1] = s.i;",
         [(values.RES, 32, 5), (values.RES + 0x04, 32, 7)]),
    case("local_float_increment", "",
         "float f = 1.5f; f++; ++f; o[0] = (long)(f * 2.0f);", [(values.RES, 32, 7)]),
    # PC_INC/PC_DEC on a long long took the 16-bit path: 0xFFFF + 1 lost its carry
    case("llong_increment_carries", "",
         "long long x = 65535; x++; o[0] = (unsigned long)x;"
         " x = 65536; x--; o[1] = (unsigned long)x;",
         [(values.RES, 32, 65536), (values.RES + 0x04, 32, 65535)]),
    case("float_param_assign", "static long twice(float p) { p = p * 2.0f; return (long)(p * 2.0f); }",
         "o[0] = twice(1.5f);", [(values.RES, 32, 6)]),
    # the integer folder met float subexpressions too: a cast truncates, and
    # floating arithmetic folds in double before the conversion
    case("static_int_from_float_cast", "static int k = (int)2.75;",
         "o[0] = (long)k;", [(values.RES, 32, 2)]),
    case("static_long_from_float_product", "static long m = 2.5 * 2;",
         "o[0] = m;", [(values.RES, 32, 5)]),
]

if FIXED:
    original_sh = values.vh._sh

    def fixed_sh(args):
        if args[0] == values.vh.CC:
            args = args[:1] + ["-ffixed"] + args[1:]
        return original_sh(args)

    values.vh._sh = fixed_sh


if __name__ == "__main__":
    sys.exit(values.main())
