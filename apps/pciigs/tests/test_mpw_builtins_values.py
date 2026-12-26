#!/usr/bin/env python3
"""MPW Pascal's bit built-ins BAnd, BOr, BXor, BNot and ORD4 compute the right values.

Ledger PC-mpw-builtins.  Past PC-sym-tool, FindFileGS's link still named `BAnd` and `ord4`
undefined: pciigs does not know MPW Pascal's built-ins and compiled `JSL BAnd`.  Teach uses
BAnd (20), BOr (10), ORD4 (11), BXor (2) and BNot (2); FindFileGS BAnd (5) and ORD4 (1).
MPW Pascal declares them on LongInt: BAnd/BOr/BXor(a, b: LongInt): LongInt, BNot(a: LongInt):
LongInt, ORD4(x): LongInt (an ordinal or pointer as a LongInt).

Each case is compiled, linked with the runtime, run in the simulator and its memory read back,
at -O0 and -O2.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402


def prog(body, decls=""):
    return ("program t;\nvar a, b, c, d, e, f : longint;\n    i, j, guard : integer;\n"
            "    p : ^integer;\n" + decls +
            "begin\n  guard := 4660;\n" + body + "\nend.\n")


CASES = [
    {"name": "mpw_band_bor_bxor", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  a := $12345678;\n  b := BAnd(a, $00FF00FF);\n  c := BOr(a, $0F000000);\n"
                 "  d := BXor(a, $FFFF0000);\n  e := BNot(a)"),
     "asserts": [("b", 32, 0x00340078), ("c", 32, 0x1F345678), ("d", 32, 0xEDCB5678),
                 ("e", 32, 0xEDCBA987), ("guard", 16, 4660)]},
    # Integer arguments widen to LongInt (sign-extended), as a LongInt formal takes them.
    {"name": "mpw_bit_integer_args", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  i := -2;\n  j := $00F0;\n  a := BAnd(i, j);\n  b := BOr(i, 1);\n"
                 "  c := BAnd(i, $FFFF0000);\n  i := BAnd(j, $0030)"),
     "asserts": [("a", 32, 0x000000F0), ("b", 32, 0xFFFFFFFF), ("c", 32, 0xFFFF0000),
                 ("i", 16, 0x0030), ("guard", 16, 4660)]},
    {"name": "mpw_ord4", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  i := -3;\n  a := ORD4(i);\n  b := ord4(70) * 1000;\n  new(p);\n"
                 "  c := ORD4(p);\n  d := BAnd(ORD4(p), $00FFFFFF);\n  if c = d then f := 1 else f := 0;\n"
                 "  if c <> 0 then e := 1 else e := 0"),
     "asserts": [("a", 32, 0xFFFFFFFD), ("b", 32, 70000), ("e", 32, 1), ("f", 32, 1),
                 ("guard", 16, 4660)]},
    # Ledger PC-band4.  Teach also writes bAND4 (3) and bOR4 (1), in the shape below.  Their
    # meaning is fixed by what Teach does with them: the Window Manager takes a title whose high
    # bit is set as a handle, so `bOR4($80000000,Temp)` marks one (SetWTitle) and
    # `bAND4($FFFFFF,longint(GetWTitle(w)))` recovers it.  They are BOr and BAnd on LongInt.
    {"name": "mpw_band4_bor4_teach_form", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  a := $00123456;\n  Temp := a;\n  Temp := bOR4($80000000,Temp);\n  b := Temp;\n"
                 "  c := bAND4($FFFFFF,longint(Temp));\n  i := -1;\n  d := BAND4(i, $0000FF00);\n"
                 "  e := bor4(1, 2)",
                 decls="    Temp : longint;\n"),
     "asserts": [("b", 32, 0x80123456), ("c", 32, 0x00123456), ("d", 32, 0x0000FF00),
                 ("e", 32, 3), ("guard", 16, 4660)]},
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
