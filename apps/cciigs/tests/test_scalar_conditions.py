#!/usr/bin/env python3
"""Conditions consume the whole scalar and leave a balanced expression stack."""
import sys
import test_builtin_values as values


def program(name, body, expected):
    return {
        "name": name, "lang": "c", "runtime": True,
        "src": "void main(void) { volatile int *out=(int*)VH_RESULT; " + body + " }",
        "asserts": [(values.RES, 16, expected)],
    }


values.CASES = [
    program("long_if", "long x=65536L; *out=7; if(x) *out=42;", 42),
    program("quad_if", "long long x=4294967296LL; *out=7; if(x) *out=42;", 42),
    program("pointer_if", "int *p=(int*)65536L; *out=7; if(p) *out=42;", 42),
    program("double_if", "double x=1.0; *out=7; if(x) *out=42;", 42),
    program("negative_zero", "double x=-0.0; *out=42; if(x) *out=7;", 42),
    program("long_not", "long x=65536L; *out=!x;", 0),
    program("double_not", "double x=1.0; *out=!x;", 0),
    program("long_ternary", "long x=65536L; *out=x ? 42 : 7;", 42),
    program("long_while", "long x=131072L; int n=0; while(x){++n;x-=65536L;} *out=n;", 2),
    program("long_do", "long x=131072L; int n=0; do {++n;x-=65536L;} while(x); *out=n;", 2),
    program("long_for", "long x; int n=0; for(x=131072L;x;x-=65536L) ++n; *out=n;", 2),
    program("and_shortcircuit", "long x=65536L; int n=0; int r=(x && ++n); *out=r+n;", 2),
    program("or_shortcircuit", "long x=65536L; int n=0; int r=(x || ++n); *out=r+n;", 1),
    program("and_zero", "long x=0L; int n=0; int r=(x && ++n); *out=r+n;", 0),
    program("or_zero", "long x=0L; int n=0; int r=(x || ++n); *out=r+n;", 2),
    program("nested_condition", "long a=65536L; double b=1.0; *out=(a && b) ? 42 : 7;", 42),
    program("bool_float_init", "double x=1.0; _Bool b=x; *out=b;", 1),
    program("bool_quad_init", "long long x=4294967296LL; _Bool b=x; *out=b;", 1),
    program("bool_float_assign", "double x=1.0; _Bool b; b=x; *out=b;", 1),
    program("bool_quad_assign", "long long x=4294967296LL; _Bool b; b=x; *out=b;", 1),
    program("bool_float_cast", "double x=1.0; *out=(_Bool)x;", 1),
    program("bool_quad_cast", "long long x=4294967296LL; *out=(_Bool)x;", 1),
    program("bool_negative_zero", "double x=-0.0; _Bool b=x; *out=b;", 0),
]


if __name__ == "__main__":
    sys.exit(values.main())
