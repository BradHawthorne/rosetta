#!/usr/bin/env python3
"""MPW SANE Num2Str and Str2Num in the owned runtime.  Ledger P-sane-dec.

GSCalc formats with `Num2Str(theFormat, MyReal2, DataString)` and reads with
`MyReal2 := Str2Num(DataString)`, routines of MPW's SANE unit that the owned runtime lacked
(the link reported Num2Str undefined).  The runtime builds them from SANE calls whose operands
are Apple's (GSToolbox/SANE/sane.asm; A.U.G/Finder all.macros FOPRF/FOPRD):
  Num2Str: FX2DEC (FP816 $000B: format, source, decimal) then Dec2Str (DecStr816 $0001: format,
           decimal, string);
  Str2Num: Str2Dec (DecStr816 $0000: string, index, decimal, validPrefix) then FDEC2X (FP816
           $0009: decimal, destination).
The simulator models B2D and DecStr816 from the same source (ledger P-sane-dec).

Expected texts follow sane.asm Dec2Str: a FLOAT number starts with '-' or a blank and ends
`e+n`/`e-n`; a FIXED one has no leading blank.  Each case sets a flag in Pascal; the stack
guard and a later toolbox call (MMStartUp) check the balance.  -O0 and -O2.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

DECLS = ("type DecStr = String[255];\n"
         "  DecForm = packed record style: integer; digits: integer end;\n"
         "procedure Num2Str(f: DecForm; x: Extended; var s: DecStr); external;\n"
         "function Str2Num(s: DecStr): Extended; external;\n"
         "function MMStartUp: integer; TOOL ($02, $02);\n")


def prog(body):
    return ("program t;\n" + DECLS +
            "var f: DecForm; x: Extended; s: DecStr;\n"
            "    ok1, ok2, ok3, ok4, i, guard : integer;\n"
            "begin\n  guard := 4660; ok1 := 0; ok2 := 0; ok3 := 0; ok4 := 0;\n" + body + "\nend.\n")


def fmt(style, digits, value, text, flag):
    return (f"  f.style := {style}; f.digits := {digits}; x := {value};\n"
            f"  Num2Str(f, x, s);\n  if s = '{text}' then {flag} := 1;\n")


CASES = [
    {"name": "num2str_float_and_fixed", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog(fmt(0, 5, "125.0", " 1.2500e+2", "ok1") + fmt(1, 2, "-3.5", "-3.50", "ok2") +
                 fmt(1, 0, "42.0", "42", "ok3") + fmt(1, 3, "0.25", "0.250", "ok4") +
                 "  i := MMStartUp"),
     "asserts": [("ok1", 16, 1), ("ok2", 16, 1), ("ok3", 16, 1), ("ok4", 16, 1),
                 ("i", 16, 0x1001), ("guard", 16, 4660)]},
    {"name": "str2num_values", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  s := '  -12.5e1';\n  x := Str2Num(s);\n  if x = -125.0 then ok1 := 1;\n"
                 "  x := Str2Num('42');\n  if x = 42.0 then ok2 := 1;\n"
                 "  f.style := 1; f.digits := 2; x := 7.25;\n  Num2Str(f, x, s);\n"
                 "  x := Str2Num(s);\n  if x = 7.25 then ok3 := 1;\n"
                 "  if s = '7.25' then ok4 := 1;\n  i := MMStartUp"),
     "asserts": [("ok1", 16, 1), ("ok2", 16, 1), ("ok3", 16, 1), ("ok4", 16, 1),
                 ("i", 16, 0x1001), ("guard", 16, 4660)]},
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
