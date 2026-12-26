#!/usr/bin/env python3
"""A TOOL function's result comes back through the result space the caller pushes.  Ledger PC-tool-result.

The Tool Locator ABI: the caller pushes result space (one word for an Integer or Boolean, two
for a LongInt, pointer or handle), then the arguments, then `LDX #fnts / JSL $E10000`; the
tool writes its result into that space and the caller pulls it.  pciigs pushed no result space
and, after the JSL, pushed A as the result (`JSL $E10000 / PHA`): the tool wrote its result over
the caller's frame and the program read a stale A.  The GS/OS C/Pascal products call TOOL
functions everywhere (GSCalc `band(GetMasterSCB,$80)`, Teach and FindFileGS's Memory Manager
calls).

The simulator models MMStartUp ($0202: user ID $1001 in the result space), NewHandle ($0902:
four arguments, a handle from $C000 up) and FindHandle ($1A02: a block address back to its
handle).  Each case runs at -O0 and -O2: a parameterless call, a call in an expression and a
condition, two-word results with arguments, and the stack staying balanced (a guard and a
later call after several calls).
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

DECLS = ("type LP = ^longint;\n"
         "function MMStartUp: integer; TOOL ($02, $02);\n"
         "function NewHandle(size: longint; id, attr: integer; loc: longint): longint;"
         " TOOL ($09, $02);\n"
         "function FindHandle(p: longint): longint; TOOL ($1A, $02);\n")


def prog(body):
    return ("program t;\n" + DECLS +
            "var a, b, h, h2 : longint;\n    i, j, k, guard : integer;\n"
            "begin\n  guard := 4660;\n" + body + "\nend.\n")


CASES = [
    {"name": "tool_word_result", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  i := MMStartUp;\n  j := MMStartUp + 1;\n"
                 "  if MMStartUp = $1001 then k := 1 else k := 0"),
     "asserts": [("i", 16, 0x1001), ("j", 16, 0x1002), ("k", 16, 1), ("guard", 16, 4660)]},
    # NewHandle's stub hands out consecutive 4-byte master pointers from $C000; FindHandle
    # maps a block address back to its handle.
    {"name": "tool_long_result_with_arg", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  h := NewHandle(16, $1001, 0, 0);\n  h2 := NewHandle(8, $1001, 0, 0);\n"
                 "  a := h2 - h;\n  b := FindHandle(LP(h2)^);\n"
                 "  if b = h2 then i := 1 else i := 0;\n"
                 "  if h >= $C000 then j := 1 else j := 0;\n  k := MMStartUp"),
     "asserts": [("a", 32, 4), ("i", 16, 1), ("j", 16, 1), ("k", 16, 0x1001),
                 ("guard", 16, 4660)]},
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
