#!/usr/bin/env python3
"""-ffixed Pascal programs that use the string and integer runtime, linked against rt_fixed.omf alone.

rt_fixed.omf is the -ffixed drop-in for rt.omf, and a program links exactly
one runtime object.  It only carried the float routines, so a -ffixed Pascal
program using a string routine (~CONCAT, ~POS, ~STRASSIGN) or longint
multiply/divide (~MUL32, ~DIV32) failed to link: those live in rt.s.  The fix
splits rt.s into the shared integer/string/IO runtime and the SANE float
layer, and both runtimes assemble the shared part.

Each case also rounds a real, so it needs both halves of the fixed runtime.
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import value_harness as vh  # noqa: E402


def prog(body, decls=""):
    return ("program t;\nvar s, u : string[40];\n    n, p, guard : integer;\n"
            "    li : longint;\n    r : real;\n" + decls +
            "begin\n  guard := 4660;\n" + body + "\nend.\n")


CASES = [
    # concat + pos + length (~CONCAT ~POS) with a real round (~Round)
    {"name": "pfixed_rt_strings", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  s := 'HELLO';\n  u := concat(s, 'WORLD');\n  p := pos('WOR', u);\n"
                 "  r := 2.5;\n  n := length(u) * 100 + p * 10 + round(r)"),
     "asserts": [("n", 16, 10 * 100 + 6 * 10 + 3), ("p", 16, 6), ("guard", 16, 4660)]},
    # longint multiply and divide (~MUL32 ~DIV32) beside a real
    {"name": "pfixed_rt_longint", "lang": "pascal", "runtime": True, "load": 0x2000,
     "src": prog("  li := 100000;\n  li := li * 7 div 3;\n  r := 1.25;\n  n := round(r * 4.0)"),
     "asserts": [("li", 32, 700000 // 3), ("n", 16, 5), ("guard", 16, 4660)]},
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
