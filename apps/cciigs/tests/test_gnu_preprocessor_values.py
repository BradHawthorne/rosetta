#!/usr/bin/env python3
"""GNU preprocessor forms (census group P), run to their values at -O0 and -O2.

The GSnux census of a gutted Linux kernel found these preprocessor forms behind nearly every unit: printk's
`, ##__VA_ARGS__`, older macros' named variadics (`args...`), C23's __VA_OPT__, __COUNTER__ behind every
BUILD_BUG_ON's __UNIQUE_ID, __has_attribute/__has_builtin selecting compiler features, _Pragma inside macros, and
macro names that are keywords (`#define inline ...`). Each case computes a value that only the right expansion
gives.

Modes (the owner's guardrail: GNU forms are added, not imposed): keyword-named macros are ISO and hold everywhere;
_Pragma is C99 and holds in the default mode; __VA_OPT__, defined(__has_include) and __has_c_attribute are C23 (or
GNU mode); the rest is GNU mode only (--std=gnu*, -fgnu-extensions).  The DEFAULT_MODE cases check that the default
mode still sees those names as it always did.

usage: test_gnu_preprocessor_values.py --cc ... --as ... --ln ... --sim ... --rt ...
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # also under python -I
import test_builtin_values as values  # noqa: E402


GNU = ["--std=gnu11"]


def case(name, globals_src, body, asserts, cflags=()):
    return {"name": name, "lang": "c", "runtime": True, "cflags": list(cflags),
            "src": "static volatile unsigned int *o;\n" + globals_src
                   + "\nvoid main(void) { o = (volatile unsigned int *)VH_RESULT;\n" + body + "\n}",
            "asserts": asserts}


CASES_KEYWORD_NAMES = [
    # a macro named like a keyword: `#define int long` must turn the declaration into a long
    # (two declarations on their own lines: before the fix, the ignored #define left `long` in the token stream,
    # which made only the first one long)
    case("define_keyword_name", "#define int long\nstatic int big = 70000;\nstatic int big2 = 70000;\n#undef int",
         "o[0] = (unsigned int)(big >> 16); o[1] = sizeof(big); o[2] = (unsigned int)(big2 >> 16);",
         [(values.RES, 16, 1), (values.RES + 0x02, 16, 4), (values.RES + 0x04, 16, 1)]),
    case("ifdef_keyword_name", "#define inline __inline__\n#ifdef inline\nstatic int seen = 1;\n#else\n"
                               "static int seen = 0;\n#endif",
         "o[0] = seen;", [(values.RES, 16, 1)]),
    case("defined_keyword_name", "#define const\n#if defined(const)\nstatic int seen = 2;\n#else\n"
                                 "static int seen = 0;\n#endif\n#undef const",
         "o[0] = seen;", [(values.RES, 16, 2)]),
]

CASES_BUILTIN_MACROS = [
    case("counter_unique_names", "#define P2(a, b) a ## b\n#define P(a, b) P2(a, b)\n"
                                 "static int P(v, __COUNTER__) = 10;\nstatic int P(v, __COUNTER__) = 20;",
         "o[0] = v0 * 100 + v1;", [(values.RES, 16, 1020)]),
    case("counter_counts", "",
         "int a = __COUNTER__; int b = __COUNTER__; int c = __COUNTER__; o[0] = a + b * 10 + c * 100;",
         [(values.RES, 16, 210)]),
    case("include_level_top", "", "o[0] = __INCLUDE_LEVEL__ + 5;", [(values.RES, 16, 5)]),
    case("base_file_string", "", "o[0] = sizeof(__BASE_FILE__) > 1;", [(values.RES, 16, 1)]),
]

CASES_VARIADIC = [
    # the GNU comma: `, ## __VA_ARGS__` swallows the comma when no variadic arguments are given
    case("gnu_comma_empty", "#define LAST(a, ...) (a , ##__VA_ARGS__)",
         "o[0] = LAST(3);", [(values.RES, 16, 3)]),
    case("gnu_comma_present", "#define LAST(a, ...) (a , ##__VA_ARGS__)",
         "o[0] = LAST(3, 9);", [(values.RES, 16, 9)]),
    case("gnu_comma_spaced", "#define LAST(a, ...) (a, ## __VA_ARGS__)",
         "o[0] = LAST(4); o[1] = LAST(4, 8);", [(values.RES, 16, 4), (values.RES + 0x02, 16, 8)]),
    case("gnu_comma_sole_variadic", "#define ONE(...) one(9, ##__VA_ARGS__)\n"
                                    "static int one(int a) { return a; }",
         "o[0] = ONE();", [(values.RES, 16, 9)]),
    # GNU named variadic parameters
    case("named_variadic", "#define LAST2(a, rest...) (a , ## rest)",
         "o[0] = LAST2(5); o[1] = LAST2(5, 7);", [(values.RES, 16, 5), (values.RES + 0x02, 16, 7)]),
    case("named_variadic_plain", "#define SUM3(args...) sum3(args)\n"
                                 "static int sum3(int a, int b, int c) { return a + b + c; }",
         "o[0] = SUM3(1, 2, 3);", [(values.RES, 16, 6)]),
    # C23 __VA_OPT__
    case("va_opt_empty", "#define OPT(a, ...) (a __VA_OPT__(+ 100))",
         "o[0] = OPT(1);", [(values.RES, 16, 1)]),
    case("va_opt_present", "#define OPT(a, ...) (a __VA_OPT__(+ 100))",
         "o[0] = OPT(1, x);", [(values.RES, 16, 101)]),
    case("va_opt_with_args", "#define F(a, ...) f2(a __VA_OPT__(,) __VA_ARGS__)\n"
                             "static int f2(int a, int b) { return a * 10 + b; }\n"
                             "#define G(a, ...) g1(a __VA_OPT__(,) __VA_ARGS__)\nstatic int g1(int a) { return a; }",
         "o[0] = F(4, 2); o[1] = G(7);", [(values.RES, 16, 42), (values.RES + 0x02, 16, 7)]),
]

CASES_HAS = [
    case("has_attribute_known", "#if defined(__has_attribute) && __has_attribute(noreturn) && __has_attribute(__aligned__)"
                                "\nstatic int r = 1;\n#else\nstatic int r = 0;\n#endif",
         "o[0] = r;", [(values.RES, 16, 1)]),
    # an attribute cciigs doesn't implement must not claim support
    case("has_attribute_unimplemented", "#if __has_attribute(cleanup)\nstatic int r = 1;\n#else\nstatic int r = 0;\n#endif",
         "o[0] = r;", [(values.RES, 16, 0)]),
    # cciigs implements no __builtin_* yet: __has_builtin is defined and says so
    case("has_builtin_defined", "#if defined(__has_builtin) && !__has_builtin(__builtin_expect)\nstatic int r = 1;\n"
                                "#else\nstatic int r = 0;\n#endif",
         "o[0] = r;", [(values.RES, 16, 1)]),
    case("has_builtin_absent", "#if __has_builtin(__builtin_no_such_thing)\nstatic int r = 1;\n#else\nstatic int r = 0;\n#endif",
         "o[0] = r;", [(values.RES, 16, 0)]),
    case("has_include_defined", "#if defined(__has_include)\nstatic int r = 1;\n#else\nstatic int r = 0;\n#endif",
         "o[0] = r;", [(values.RES, 16, 1)]),
    case("has_c_attribute_defined", "#if defined(__has_c_attribute)\nstatic int r = 1;\n#else\nstatic int r = 0;\n#endif",
         "o[0] = r;", [(values.RES, 16, 1)]),
    case("ifdef_builtin_names", "#if defined(__COUNTER__) && defined(__BASE_FILE__) && defined(__INCLUDE_LEVEL__)\n"
                                "static int r = 1;\n#else\nstatic int r = 0;\n#endif",
         "o[0] = r;", [(values.RES, 16, 1)]),
]

CASES_PRAGMA = [
    case("pragma_operator_in_macro", "#define DIAG _Pragma(\"GCC diagnostic push\")\nDIAG static int pv = 5;",
         "o[0] = pv;", [(values.RES, 16, 5)]),
    case("pragma_operator_direct", "_Pragma(\"GCC diagnostic ignored \\\"-Wunused\\\"\") static int pw = 6;",
         "o[0] = pw;", [(values.RES, 16, 6)]),
    case("pragma_operator_in_function", "#define PUSH _Pragma(\"GCC diagnostic push\")\n#define POP _Pragma(\"GCC diagnostic pop\")",
         "PUSH int t = 7; POP o[0] = t;", [(values.RES, 16, 7)]),
]


def gnu(cases):
    for c in cases:
        c["cflags"] = GNU
    return cases


IF_R = "\nstatic int r = 1;\n#else\nstatic int r = 0;\n#endif"

CASES_C23 = [
    case("va_opt_c23", "#define F(a, ...) f2(a __VA_OPT__(,) __VA_ARGS__)\n"
                       "static int f2(int a, int b) { return a * 10 + b; }\n"
                       "#define G(a, ...) (a __VA_OPT__(+ 100))",
         "o[0] = F(4, 2); o[1] = G(7); o[2] = G(7, q);", [(values.RES, 16, 42), (values.RES + 0x02, 16, 7), (values.RES + 0x04, 16, 107)],
         cflags=["--std=c23"]),
    case("has_include_c23", "#if defined(__has_include) && defined(__has_c_attribute) && !__has_c_attribute(nodiscard)"
                            + IF_R,
         "o[0] = r;", [(values.RES, 16, 1)], cflags=["--std=c23"]),
]

# The default mode: _Pragma (C99) works; the GNU names are what they always were.
DEFAULT_MODE = [
    case("pragma_operator_default", "#define DIAG _Pragma(\"GCC diagnostic push\")\nDIAG static int pv = 5;",
         "o[0] = pv;", [(values.RES, 16, 5)]),
    case("gnu_names_default", "static int __COUNTER__ = 4, __INCLUDE_LEVEL__ = 3;\n"
                              "#if defined(__has_attribute) || defined(__has_builtin) || defined(__has_include)"
                              + IF_R,
         "o[0] = __COUNTER__ + __INCLUDE_LEVEL__; o[1] = r;", [(values.RES, 16, 7), (values.RES + 0x02, 16, 0)]),
    case("gnu_comma_with_args_default", "#define LAST(a, ...) (a , ##__VA_ARGS__)",
         "o[0] = LAST(3, 9);", [(values.RES, 16, 9)]),
]

values.CASES = (CASES_KEYWORD_NAMES + gnu(CASES_BUILTIN_MACROS + CASES_VARIADIC + CASES_HAS + CASES_PRAGMA)
                + CASES_C23 + DEFAULT_MODE)

if __name__ == "__main__":
    sys.exit(values.main())

