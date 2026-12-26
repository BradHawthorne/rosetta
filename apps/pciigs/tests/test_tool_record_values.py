#!/usr/bin/env python3
"""A TOOL function with a record result of more than two words.  Ledger PC-tool-rec.

GSCalc divides with IntMath's LongDivide ($0D0B): `divResult := LongDivide(XLong,$10)` and reads
`divResult.quotient`.  The Tool Locator ABI: the caller pushes the result space (four words for
LongDivRec, quotient then remainder), the arguments, `LDX #$0D0B / JSL $E10000`, and pulls the
result (A.U.G/Finder: `_LongDivide / pla / sta BlocksIn1MB / plx / plx / plx`).  pciigs treated a
record result as a 4-byte value: two words of space and nothing to pull the rest.

The simulator's LongDivide stub divides as unsigned; the operands here are positive.  Cases, at
-O0 and -O2: the record assigned and both fields read; two results held in two records keep their own
values (each copy is taken before the next call); the stack stays balanced (a guard and a later
call).
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

DECLS = ("type LongDivRec = record quotient, remainder: longint end;\n"
         "function LongDivide(dividend, divisor: longint): LongDivRec; TOOL ($0D, $0B);\n"
         "function MMStartUp: integer; TOOL ($02, $02);\n")


def prog(body):
    return ("program t;\n" + DECLS +
            "var d, e: LongDivRec;\n    a, b, c : longint;\n    i, guard : integer;\n"
            "begin\n  guard := 4660;\n" + body + "\nend.\n")


CASES = [
    {"name": "tool_record_result_fields", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  d := LongDivide(100000, 16);\n  a := d.quotient;\n  b := d.remainder;\n"
                 "  d := LongDivide(1000003, 1000);\n  c := d.remainder;\n  i := MMStartUp"),
     "asserts": [("a", 32, 6250), ("b", 32, 0), ("c", 32, 3), ("i", 16, 0x1001),
                 ("guard", 16, 4660)]},
    {"name": "tool_record_results_held_together", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  d := LongDivide(70000, 7);\n  e := LongDivide(905, 100);\n"
                 "  a := d.quotient + e.remainder;\n  i := MMStartUp"),
     "asserts": [("a", 32, 10005), ("i", 16, 0x1001), ("guard", 16, 4660)]},
]


def main():
    for flag in ("--pc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    failures = 0
    for opt in ("-O0", "-O2"):
        for item in CASES:
            ok, log = vh.run_case(item, opt=opt)
            if ok is None:
                print(log)
                return 77
            print(f"{'PASS' if ok else 'FAIL'} {opt} {item['name']}")
            if not ok:
                failures += 1
                print(log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
