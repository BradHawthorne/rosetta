#!/usr/bin/env python3
"""MPW IIGS Pascal INLINE routines emit their operand bytes at the call.  Ledger PC-inline.

pciigs skipped an INLINE operand list and made the routine external, so every use compiled to
`JSL name` against a symbol nothing defines: Teach's MyDoModalWindow and myShowClipboard, GSCalc's
mySANEStartUp/mySANEShutDown/mySANEStatus/myScrapStatus stayed undefined at the link.

The corpus's form (GSCalc, Teach, FindFileGS): each `$` constant is as many little-endian bytes
as its hex digits say (`$020AA2` = A2 0A 02, LDX #$020A; `$E1000022` = 22 00 00 E1, JSL $E10000;
`$0000A9` = A9 00 00, LDA #0: leading zeros count); a quoted name is its 3-byte address
(`$8F,'_toolErr'` = STA >_toolErr).  An INLINE function is called like a TOOL function: result
space, then the arguments, then the bytes; the result is left in the result space.

Cases, in the simulator at -O0 and -O2:
  - a function with no arguments: MMStartUp ($0202) as GSCalc writes its tool INLINEs, plus the
    `_toolErr` store (`BCS +3; LDA #0; STA >_toolErr`): the result is $1001, _toolErr is 0;
  - a function with an argument and a long result: FindHandle ($1A02) after NewHandle;
  - an INLINE procedure of plain code bytes (INC a global through `LDA/INC/STA` long addressing
    against a named global) runs once per call.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

DECLS = (
    "type LP = ^longint;\n"
    "var _toolErr: integer;\n    counter: integer;\n"
    "function myMMStartUp: integer;\n"
    "  INLINE $0202A2,$E1000022,$03B0,$0000A9,$8F,'_toolErr';\n"
    "function NewHandle(size: longint; id, attr: integer; loc: longint): longint; TOOL ($09, $02);\n"
    "function myFindHandle(p: longint): longint; INLINE $A2,$1A02,$22,$E10000;\n"
    "procedure Bump; INLINE $AF,'counter',$1A,$8F,'counter';\n")


def prog(body):
    return ("program t;\n" + DECLS +
            "var a, b, h, h2 : longint;\n    i, j, k, guard : integer;\n"
            "begin\n  guard := 4660;\n  _toolErr := 77;\n  counter := 5;\n" + body + "\nend.\n")


CASES = [
    {"name": "inline_word_function_toolerr", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  i := myMMStartUp;\n  j := _toolErr;\n  k := myMMStartUp + 1"),
     "asserts": [("i", 16, 0x1001), ("j", 16, 0), ("k", 16, 0x1002), ("guard", 16, 4660)]},
    {"name": "inline_long_function_with_arg", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  h := NewHandle(16, $1001, 0, 0);\n  h2 := NewHandle(8, $1001, 0, 0);\n"
                 "  b := myFindHandle(LP(h2)^);\n  if b = h2 then i := 1 else i := 0;\n"
                 "  k := myMMStartUp"),
     "asserts": [("i", 16, 1), ("k", 16, 0x1001), ("guard", 16, 4660)]},
    {"name": "inline_procedure_code_bytes", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  Bump;\n  Bump;\n  Bump;\n  i := counter"),
     "asserts": [("i", 16, 8), ("guard", 16, 4660)]},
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
