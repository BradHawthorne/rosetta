#!/usr/bin/env python3
"""GNU keyword spellings and stray semicolons (census group A), run to their values at -O0 and -O2.

The GSnux census of a gutted Linux kernel found these accept-and-ignore forms in nearly every translation unit:
  * keyword spellings: __typeof__, __typeof, __typeof_unqual__, __const, __const__, __signed__, __signed,
    __restrict, __restrict__, __volatile__, __volatile, __inline__, __inline;
  * __extension__ before a declaration and before an expression (it only silences pedantic warnings);
  * a stray ';' in a struct member list (`int a;;`) and at file scope (`int a; ;`).
Each case checks the program still computes the right value, so a spelling taken as a plain identifier (an
implicit declaration, an EXTERN symbol) or a dropped qualifier fails.

The spellings and __extension__ are GNU mode only (--std=gnu*, -fgnu-extensions): in the ISO/ORCA modes they stay
ordinary identifiers, as they always were, so an ORCA- or MPW-era source using one as a name keeps its meaning
(the ORCA_MODE cases).  The stray semicolons were hard errors; they are accepted in every mode, with a warning
outside GNU mode.

usage: test_gnu_spellings_values.py --cc ... --as ... --ln ... --sim ... --rt ...
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # also under python -I
import test_builtin_values as values  # noqa: E402


GNU = ["--std=gnu11"]


def case(name, globals_src, body, asserts, cflags=GNU):
    return {"name": name, "lang": "c", "runtime": True, "cflags": cflags,
            "src": "static volatile unsigned int *o;\n" + globals_src
                   + "\nvoid main(void) { o = (volatile unsigned int *)VH_RESULT;\n" + body + "\n}",
            "asserts": asserts}


GNU_MODE = [
    case("typeof_dunder", "static int x = 5;",
         "__typeof__(x) y = x + 2; o[0] = y;", [(values.RES, 16, 7)]),
    case("typeof_single_underscore", "static int x = 5;",
         "__typeof(x) y = x * 3; o[0] = y;", [(values.RES, 16, 15)]),
    case("typeof_unqual_dunder", "static const int c = 3;",
         "__typeof_unqual__(c) z = c; z++; o[0] = z;", [(values.RES, 16, 4)]),
    case("typeof_of_type", "",
         "__typeof__(unsigned char) b = 300; o[0] = b;", [(values.RES, 16, 44)]),
    case("extension_declaration", "__extension__ typedef long long ll;",
         "ll v = 70000LL; o[0] = (unsigned int)(v >> 16);", [(values.RES, 16, 1)]),
    case("extension_expression", "",
         "o[0] = __extension__ (40 + 2);", [(values.RES, 16, 42)]),
    case("const_spellings", "static int rd(__const int *p) { return *p; }\n"
                            "static int rd2(__const__ int *p) { return *p + 1; }",
         "int k = 9; o[0] = rd(&k); o[1] = rd2(&k);", [(values.RES, 16, 9), (values.RES + 0x02, 16, 10)]),
    case("signed_spellings", "typedef __signed__ char sc; typedef __signed short ss;",
         "sc c = -1; ss s = -2; o[0] = (unsigned int)(int)c; o[1] = (unsigned int)(int)s;",
         [(values.RES, 16, 0xFFFF), (values.RES + 0x02, 16, 0xFFFE)]),
    case("restrict_spellings", "static void cp(int *__restrict a, int *__restrict__ b) { *a = *b; }",
         "int a = 0, b = 33; cp(&a, &b); o[0] = a;", [(values.RES, 16, 33)]),
    case("volatile_spellings", "static __volatile__ int v1 = 4; static __volatile int v2 = 5;",
         "o[0] = v1 + v2;", [(values.RES, 16, 9)]),
    case("inline_spellings", "static __inline__ int tri(int x) { return x * 3; }\n"
                             "static __inline int dbl(int x) { return x * 2; }",
         "o[0] = tri(4) + dbl(5);", [(values.RES, 16, 22)]),
    case("struct_extra_semicolon", "struct s { int a;; int b; };",
         "struct s v; v.a = 3; v.b = 4; o[0] = v.a * 10 + v.b; o[1] = sizeof(struct s);",
         [(values.RES, 16, 34), (values.RES + 0x02, 16, 4)]),
    case("file_scope_extra_semicolon", "static int a = 6; ;\nstatic int b = 7;;",
         "o[0] = a + b;", [(values.RES, 16, 13)]),
    case("gnu_mode_by_flag", "static __const int k = 9;",
         "__typeof__(k) j = k; o[0] = __extension__ j;", [(values.RES, 16, 9)], cflags=["-fgnu-extensions"]),
]

# The default (ISO/ORCA) mode: the GNU spellings are ordinary identifiers, exactly as before.
ORCA_MODE = [
    case("orca_mode_spellings_are_names",
         "static int __const = 2, __inline = 3, __signed__ = 4, __typeof = 5, __restrict = 6;\n"
         "static int __volatile__ = 7, __alignof__ = 8, __extension__ = 9;",
         "o[0] = __const + __inline + __signed__ + __typeof + __restrict + __volatile__ + __alignof__;"
         " o[1] = __extension__;", [(values.RES, 16, 35), (values.RES + 0x02, 16, 9)], cflags=[]),
    case("orca_mode_extra_semicolons_accepted", "struct s { int a;; int b; }; static int f = 6; ;",
         "struct s v; v.a = 1; v.b = 2; o[0] = v.a + v.b + f;", [(values.RES, 16, 9)], cflags=[]),
]

values.CASES = GNU_MODE + ORCA_MODE


if __name__ == "__main__":
    sys.exit(values.main())
