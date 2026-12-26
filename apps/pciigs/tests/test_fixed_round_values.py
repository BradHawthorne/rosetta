#!/usr/bin/env python3
"""-ffixed Pascal round(), run through rt_fixed's ~Round to its values.

Burn-down RT-09.  pciigs calls ~Round as `cg_emit_call_stackret(..., 10,
CG_TYPE_WORD)` (sema.c): ten bytes in, a two-byte integer out, SP +8 -- the
contract rt.s's ~Round keeps.  rt_fixed.s's ~Round left a four-byte long
(SP +6), so a -ffixed Pascal program read the wrong word and lost two bytes of
stack per call; its rounding of negative values was also wrong.

Pascal's round() rounds halfway values away from zero.  A 16.16 value
splits into int = floor(x) and frac in [0, 1): for x >= 0 the result is
int + (frac >= 1/2); for x < 0 it is int + (frac > 1/2).
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import value_harness as vh  # noqa: E402


def case(name, x, want):
    src = ("program t;\nvar n : integer;\n    guard : integer;\n    r : real;\n"
           "begin\n  guard := 4660;\n  r := " + x + ";\n  n := round(r)\nend.\n")
    return {"name": name, "lang": "pascal", "runtime": True, "load": 0x2000,
            "src": src, "asserts": [("n", 16, want), ("guard", 16, 4660)]}


CASES = [
    case("pfixed_round_pos_half", "2.5", 3),
    case("pfixed_round_neg_half", "-2.5", -3),
    case("pfixed_round_pos_quarter", "1.25", 1),
    case("pfixed_round_neg_quarter", "-1.25", -1),
    case("pfixed_round_neg_three_quarters_up", "-2.25", -2),
    case("pfixed_round_neg_small", "-0.75", -1),
    case("pfixed_round_neg_point_five", "-0.5", -1),
    case("pfixed_round_neg_point_two_five", "-0.25", 0),
    case("pfixed_round_carry", "255.5", 256),
    # Three calls in one expression: a call that leaves the wrong number of
    # bytes on the stack shows up as a wrong sum (or a crash).
    {"name": "pfixed_round_three_calls", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": ("program t;\nvar n : integer;\n    guard : integer;\n    r : real;\n"
             "begin\n  guard := 4660;\n  r := 2.5;\n  n := round(r) + round(r) + round(r)\nend.\n"),
     "asserts": [("n", 16, 9), ("guard", 16, 4660)]},
]


def main():
    for flag in ("--pc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    original_sh = vh._sh

    def fixed_sh(args):
        if args[0] == vh.PC:
            args = args[:1] + ["-ffixed"] + args[1:]
        return original_sh(args)

    vh._sh = fixed_sh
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
