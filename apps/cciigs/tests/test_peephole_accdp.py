#!/usr/bin/env python3
"""The native peephole reads the accumulator generator's direct page.  Ledger CG-peep-accdp.

At -O1 and above the native peephole rewrites each function's 65816 text.  It knew a direct-page
operand as a decimal number (`LDA 16`, the stack generator's form) and took every `$`-number as
a numeric address (a soft switch, I/O: never merged or dropped, CG-03).  The accumulator
generator writes its direct page as `$XX` (`STA $FA`), so none of its direct-page traffic was
seen: in the 13 corpus C files at -O2, 61 `STA $XX / LDA $XX` pairs were left as they were.

A numeric address is always written long or with four digits (`>$0000C0`, `$C030`), and a
function that touches a volatile object never goes to the accumulator generator (CG-05), so a
bare `$` and two hex digits is the accumulator generator's direct page: the peephole now reads it
as such.

A reload whose flags are live was kept.  It is also dropped now when the instruction before the
store set N and Z from A: the store changes neither, so the flags are already the reload's.

Checks (-O2 --gen=acc):
  - f1 `h = g(); return h - 5;`: no reload before the SEC;
  - f2 `t = a & 0x80; if (t) ...`: no reload between the store and the branch (AND set the flags);
  - f3 `h = g(); w = h; return h + w;`: no reload after the store to w;
  - without -O (no peephole) the reloads stay: the change is the peephole's;
  - values in the simulator for the default, -O2, --gen=acc, --shape=mpw and --gen=stack.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import value_harness as vh  # noqa: E402

FUNCS = """int w;
int g(void) { return 37; }
int f1(void) { int h; h = g(); return h - 5; }
int f2(int a) { int t; t = a & 0x80; if (t) return 1; return 0; }
int f3(void) { int h; h = g(); w = h; return h + w; }
"""
VAL = (FUNCS + "void main(void) {\n    unsigned long *o = (unsigned long *)0x14000;\n"
       "    o[0] = (unsigned long)f1(); o[1] = (unsigned long)f2(0x1C0);\n"
       "    o[2] = (unsigned long)f2(0x13F); o[3] = (unsigned long)f3();\n"
       "    o[4] = (unsigned long)w; o[5] = 0x1234;\n}\n")
EXPECT = [32, 1, 0, 74, 37, 0x1234]
ASSERTS = [(0x14000 + 4 * i, 32, v) for i, v in enumerate(EXPECT)]
failures = 0


def check(label, ok, detail=""):
    global failures
    failures += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))


def body(text, name):
    m = re.search(r"--- Function: %s\b.*?ENDP" % name, text, re.S)
    return [ln.strip() for ln in (m.group(0) if m else "").splitlines()
            if ln.startswith("        ") and ln.split() and not ln.strip().startswith(";")]


def reloads(b):
    """STA $XX followed (past at most one other store) by LDA $XX."""
    out = []
    for i, ln in enumerate(b):
        m = re.match(r"STA (\$[0-9A-F]{2})$", ln)
        if not m:
            continue
        for k in (i + 1, i + 2):
            if k < len(b) and b[k] == "LDA " + m.group(1):
                out.append((ln, b[k]))
            if k < len(b) and not b[k].startswith("STA "):
                break
    return out


def main():
    for flag in ("--cc", "--as", "--ln", "--sim", "--rt"):
        if flag not in sys.argv:
            print("ERROR: required tool/runtime argument missing: " + flag)
            return 2
    cc = vh._explicit("--cc")
    runtime = vh._explicit("--rt")
    vh._runtime_obj = lambda tmp: (runtime, None)
    with tempfile.TemporaryDirectory() as td:
        c, s = os.path.join(td, "f.c"), os.path.join(td, "f.s")
        open(c, "w", encoding="ascii", newline="\n").write(FUNCS)
        for flags, label, want in ((["-O2", "--gen=acc"], "-O2", False), (["--gen=acc"], "no -O", True)):
            r = subprocess.run([cc, "-S", "-o", s, c] + flags, capture_output=True, text=True)
            t = open(s).read() if r.returncode == 0 else ""
            for n in ("f1", "f2", "f3"):
                b = body(t, n)
                check(f"{label}: {n} " + ("keeps its reload" if want else "has no reload"),
                      bool(b) and bool(reloads(b)) == want, b)
    case = {"name": "peephole_accdp_values", "lang": "c", "runtime": True, "load": 0x2000,
            "src": VAL, "asserts": ASSERTS}
    for opt, label in ((None, "default"), ("-O2", "-O2"), ("--gen=acc", "--gen=acc"),
                       ("--shape=mpw", "MPW shape"), ("--gen=stack", "stack generator")):
        ok, log = vh.run_case(dict(case), opt=opt)
        if ok is None:
            print(log)
            return 77
        check(f"values, {label}", bool(ok),
              "\n".join(ln for ln in log.splitlines()
                        if re.search(r"MISMATCH|REFUSED|violation|FAULT", ln))[:1500])
    print(f"\n{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
