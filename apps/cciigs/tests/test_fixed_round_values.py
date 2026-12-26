#!/usr/bin/env python3
"""The fixed runtime supplies the C round ABI as well as the SANE runtime."""
import sys
import test_builtin_values as values


values.CASES = [
    values.case("fixed_round_positive_half", "double round(double);", "round(2.5)==3.0", 1),
    values.case("fixed_round_negative_half", "double round(double);", "round(-2.5)==-3.0", 1),
    values.case("fixed_round_positive_fraction", "double round(double);", "round(1.25)==1.0", 1),
    values.case("fixed_round_negative_fraction", "double round(double);", "round(-1.25)==-1.0", 1),
    values.case("fixed_round_positive_zero", "double round(double);", "round(0.25)==0.0", 1),
    values.case("fixed_round_negative_zero", "double round(double);", "round(-0.25)==0.0", 1),
    values.case("fixed_round_carry", "double round(double);", "round(255.5)==256.0", 1),
    {"name": "fixed_lround_positive_half", "lang": "c", "runtime": True,
     "src": "long lround(double); void main(void){*(volatile long*)VH_RESULT=lround(2.5);}",
     "asserts": [(values.RES,32,3)]},
    {"name": "fixed_lround_negative_half", "lang": "c", "runtime": True,
     "src": "long lround(double); void main(void){*(volatile long*)VH_RESULT=lround(-2.5);}",
     "asserts": [(values.RES,32,-3)]},
]
original_sh = values.vh._sh


def fixed_sh(args):
    if args[0] == values.vh.CC:
        args = args[:1] + ["-ffixed"] + args[1:]
    return original_sh(args)


values.vh._sh = fixed_sh


if __name__ == "__main__":
    sys.exit(values.main())
