#!/usr/bin/env python3
"""A discarded call to free or exit pops nothing.  Ledger CC-voidbuiltin.

The front end lowers free(p) to ~free and exit(n) to ~exit, void runtime calls, whatever the
program declares (try_emit_string_builtin).  A call used as a statement has its result popped
by its C type (discard_expr_value); CC-builtin-discard made the lowered calls pop what they
really leave (string_builtin_result_bytes), but free and exit were not among them.  Called
without <stdlib.h>, each is implicitly an int function, so the statement popped two bytes the
void call never pushed: after ~free that is a word of the caller's frame (the function returned
through a wrong address), in every code shape.  After ~exit it is never reached, but the
accumulator generator, which finds nothing to pop, left the function to the stack generator
(AristotlePatch main.c's main in the corpus, `exit(1)` without <stdlib.h>).  Now neither pops.

Compiled with --std=c89, where a call to an undeclared function declares it (as the corpus is).

Checks:
  - the IR of g1 (free(p) without a declaration), g2 (two free calls) and h1 (exit(3)) has no
    PC_POP after the ~free / ~exit call;
  - --gen=acc: g1, g2 and h1 are the accumulator generator's;
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack:
    each function returns, with its value, and a global it sets after the call is set.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

FUNCS = """int after;
int g1(char *p) { free(p); after = 5; return 7; }
int g2(int k) { int s; s = k; free((char *)0); s = s + 1; free((char *)0); return s; }
void h1(int c) { if (c) exit(3); after = after + 9; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    o[0] = (unsigned long)(long)g1((char *)0); o[1] = (unsigned long)(long)after;\n"
       "    o[2] = (unsigned long)(long)g2(4);\n"
       "    h1(0); o[3] = (unsigned long)(long)after;\n"
       "    o[4] = 0x1234;\n}\n")
EXPECT = [7, 5, 5, 14, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(EXPECT)]
failures = 0


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    with tempfile.TemporaryDirectory() as td:
        c, s, j = (os.path.join(td, n) for n in ("f.c", "f.s", "f.json"))
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        r = subprocess.run([cc, "-S", "--std=c89", "--gen=acc", "--dump-ir-json", j, "-o", s, c],
                           capture_output=True, text=True)
        funcs = {}
        if r.returncode == 0 and os.path.exists(j):
            funcs = {f["name"]: f["nodes"] for f in json.load(open(j))["functions"]}
        t = open(s).read() if r.returncode == 0 else ""
        for name, callee in (("g1", "~free"), ("g2", "~free"), ("h1", "~exit")):
            ns = funcs.get(name, [])
            after = [ns[i + 1]["op"] for i, n in enumerate(ns[:-1])
                     if n["op"] == "PC_CUP" and n.get("str") == callee]
            check(f"IR: {name} has no PC_POP after {callee}",
                  bool(after) and "PC_POP" not in after, after or r.stderr[-300:])
            m = re.search(r"--- Function: %s\b[^\n]*" % name, t)
            check(f"--gen=acc: {name} is the accumulator generator's",
                  bool(m) and "(accumulator generator)" in m.group(0),
                  t[m.start():m.start() + 200] if m else "")
    case = {"name": "cc_voidbuiltin_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS, "cflags": ["--std=c89"]}
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation|FAULT|SIMSTAT", ln))[:1500])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
