#!/usr/bin/env python3
"""strlen's word result is widened to its declared type wherever it is used.  Ledger CC-strlen-width.

<string.h> declares `size_t strlen(const char *)` and size_t is unsigned long (4 bytes); the
runtime's ~strlen returns a 16-bit word.  try_emit_string_builtin widened the word by the call
node's own `type`, which the parser leaves unset on a call, so the result stayed one word while
the surrounding expression took two: `o[5] = strlen(s);` popped a word that was never pushed and
the function returned with the stack 2 bytes off (found by R-logon-clib's test; Logon calls
strlen).

Cases (at -O0 and -O2), each ending with a guard local that a shifted stack would corrupt:
  - `o[i] = strlen(s)` with <string.h>: a store through a pointer to unsigned long;
  - strlen in 32-bit arithmetic and as a long argument;
  - the control: with an `int strlen();` declaration and no header the result stays a word.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

HDR = "#include <string.h>\nunsigned long *const o = (unsigned long *)0x14000;\n"

CASES = [
    {"name": "strlen_stored_through_ulong_pointer", "lang": "c", "runtime": True, "load": 0x2000,
     "src": HDR + "void main(void) {\n"
                  "  unsigned guard = 0x1234;\n"
                  "  o[0] = strlen(\"LOGON\");\n"
                  "  o[1] = strlen(\"\");\n"
                  "  o[2] = guard;\n"
                  "}\n",
     "asserts": [(0x14000, 32, 5), (0x14004, 32, 0), (0x14008, 32, 0x1234)]},
    {"name": "strlen_in_long_arithmetic_and_argument", "lang": "c", "runtime": True,
     "load": 0x2000,
     "src": HDR + "long twice(long v) { return v + v; }\n"
                  "void main(void) {\n"
                  "  unsigned guard = 0x4321;\n"
                  "  unsigned long n;\n"
                  "  n = strlen(\"abc\") + 0x10000L;\n"
                  "  o[0] = n;\n"
                  "  o[1] = twice(strlen(\"abcdefg\"));\n"
                  "  o[2] = guard;\n"
                  "}\n",
     "asserts": [(0x14000, 32, 0x10003), (0x14004, 32, 14), (0x14008, 32, 0x4321)]},
    {"name": "strlen_declared_int_stays_word", "lang": "c", "runtime": True, "load": 0x2000,
     "src": "int strlen();\nunsigned long *const o = (unsigned long *)0x14000;\n"
            "void main(void) {\n"
            "  unsigned guard = 0x5678;\n"
            "  int n;\n"
            "  n = strlen(\"four\");\n"
            "  o[0] = n;\n"
            "  o[1] = guard;\n"
            "}\n",
     "asserts": [(0x14000, 32, 4), (0x14004, 32, 0x5678)]},
]


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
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
