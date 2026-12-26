#!/usr/bin/env python3
"""Execute C built-ins through the actual runtime, at both optimization levels."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import value_harness as vh

# Ledger LOOPX-03: results go to the harness's out-of-image slot, never to a
# literal bank-0 address (run_case refuses one inside the linked image).  C
# sources name it VH_RESULT; asserts here and in every module that imports
# this one as `values` use RES / values.RES.
RES = vh.RESULT_SLOT


def case(name, declaration, expression, expected):
    return {
        "name": name, "lang": "c", "runtime": True,
        "src": declaration + "\nvoid main(void) { volatile int *out=(int*)VH_RESULT; "
               "*out = (" + expression + "); }\n",
        "asserts": [(RES, 16, expected)],
    }


CASES = [
    case("sqrt_double", "double sqrt(double x);", "sqrt(81.0) == 9.0", 1),
    case("sqrt_float", "float sqrtf(float x);", "sqrtf(49.0f) == 7.0f", 1),
    case("sin_zero", "double sin(double x);", "sin(0.0) == 0.0", 1),
    case("cos_zero", "double cos(double x);", "cos(0.0) == 1.0", 1),
    case("exp_zero", "double exp(double x);", "exp(0.0) == 1.0", 1),
    case("log_one", "double log(double x);", "log(1.0) == 0.0", 1),
    case("atan_zero", "double atan(double x);", "atan(0.0) == 0.0", 1),
    case("nested_math", "double sqrt(double x); double cos(double x);",
         "sqrt(64.0) + cos(0.0) == 9.0", 1),
    case("sqrt_expression", "double sqrt(double x);", "sqrt(40.0 + 9.0) == 7.0", 1),
    case("fabs_negative", "double fabs(double x);", "fabs(-3.5) == 3.5", 1),
    case("round_positive_half", "double round(double x);", "round(2.5) == 3.0", 1),
    case("round_negative_half", "double round(double x);", "round(-2.5) == -3.0", 1),
    case("round_below_half", "double round(double x);", "round(0.49999999999999994) == 0.0", 1),
    case("round_positive_fraction", "double round(double x);", "round(1.25) == 1.0", 1),
    case("round_negative_fraction", "double round(double x);", "round(-1.25) == -1.0", 1),
    case("round_float_half", "float roundf(float x);", "roundf(0.5f) == 1.0f", 1),
    case("round_word_boundary", "double round(double x);", "round(65535.5) == 65536.0", 1),
    case("round_long_boundary", "double round(double x);", "round(2147483647.5) == 2147483648.0", 1),
    case("round_large_integral", "double round(double x);", "round(1.0e20) == 1.0e20", 1),
    case("lround_positive_half", "long lround(double x);", "lround(65536.5) == 65537L", 1),
    case("lround_negative_half", "long lround(double x);", "lround(-65536.5) == -65537L", 1),
    case("lround_float_half", "long lroundf(float x);", "lroundf(-2.5f) == -3L", 1),
]


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    # Use this build's prebuilt runtime (--rt) rather than assembling rt.s.
    vh._runtime_obj = lambda tmp: (runtime, None)
    failures = 0
    for opt in ("-O0", "-O2"):
        for item in CASES:
            ok, log = vh.run_case(item, opt=opt)
            print(f"{'PASS' if ok else 'FAIL'} {opt} {item['name']}")
            if not ok:
                failures += 1
                print(log)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
