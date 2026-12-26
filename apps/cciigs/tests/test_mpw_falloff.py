#!/usr/bin/env python3
"""Reaching the closing brace under --shape=mpw sets no value.  Ledger CC-mpw-falloff.

FolderPriv's synchronize is an old-style function, so its type is int, and it has no return
statement.  Apple's FOLDERPRIV ends it with the bare epilogue (TSC / CLC / ADC #$0010 / TCS /
PLD / RTL): MPW IIGS C gives the value nothing; C89 leaves it unspecified when the caller does
not use it.

cciigs loaded 0 there (LDA #$0000) and returned it through Y (TAY ... TYA), 5 bytes.  Under
--shape=mpw a function other than main that has no `return value;` now ends that way with no
value.  One that has a valued return keeps a valued fall-off, so that all its returns are of one
kind (the accumulator generator takes only that: cciigs_acc_switch and cciigs_acc_sparse caught
it).  main still returns 0 (C99 5.1.2.2.3), and the default shape still loads 0.

Checks: the assembly of each case; values in the simulator in both shapes (the caller's guard,
the explicit return's value).
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

failures = 0

FUNCS = """int g;
sync(w)
int w;
{
    g = w + 1;
}
int some(int x)
{
    if (x) return 5;
    g = 9;
}
"""
CASES = [("(sync(4), g)", 5), ("some(1)", 5), ("(some(0), g)", 9)]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + FUNCS +
       "void main(void) {\n    unsigned guard = 0x1234;\n" +
       "".join(f"    o[{i}] = (unsigned)({c});\n" for i, (c, _) in enumerate(CASES)) +
       f"    o[{len(CASES)}] = guard;\n}}\n")
ASSERTS = [(0x14000 + 4 * i, 32, v & 0xFFFF) for i, (_, v) in enumerate(CASES)]
ASSERTS.append((0x14000 + 4 * len(CASES), 32, 0x1234))


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def func(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return m.group(0) if m else ""


def ins(block):
    return [ln.split(";")[0].strip() for ln in block.splitlines()
            if ln.startswith(" ") and ln.split(";")[0].strip() not in ("", "ENDP")]


def compile_s(cc, td, src, opt):
    c, s = os.path.join(td, "f.c"), os.path.join(td, "f.s")
    open(c, "w", encoding="ascii", newline="\n").write(src)
    r = subprocess.run([cc, "-S", "--std=c89"] + ([opt] if opt else []) + ["-o", s, c],
                       capture_output=True, text=True)
    return open(s).read() if r.returncode == 0 else "COMPILE FAILED " + r.stdout + r.stderr


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)

    with tempfile.TemporaryDirectory() as td:
        t = compile_s(cc, td, FUNCS + "int main(void) { sync(1); }\n", "--shape=mpw")
        s = ins(func(t, "sync"))
        check("sync, MPW shape: ends TSC / CLC / ADC / TCS / PLD / RTL, no LDA #$0000, no TAY/TYA",
              s[-6:] == ["TSC", "CLC", s[-4], "TCS", "PLD", "RTL"] and
              s[-4].startswith("ADC #") and "LDA #$0000" not in s and "TAY" not in s, s)
        m = ins(func(t, "some"))
        check("some, MPW shape: `return 5` keeps its value (LDA #$0005)", "LDA #$0005" in m, m)
        mn = ins(func(t, "main"))
        check("main, MPW shape: still returns 0", "LDA #$0000" in mn, mn)
        t = compile_s(cc, td, FUNCS, None)
        d = func(t, "sync")
        check("default shape: sync still loads 0", re.search(r"#\$0000|#0\b", d) is not None,
              d[-500:])

    case = {"name": "mpw_falloff_values", "lang": "c", "runtime": True, "load": 0x2000,
            "cflags": ["--std=c89"], "src": VAL, "asserts": ASSERTS}
    for opt, label in (("--shape=mpw", "MPW shape"), (None, "default shape")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok), log)
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
