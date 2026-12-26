#!/usr/bin/env python3
"""The preprocessor's macro table has no fixed capacity (A4b of the 2026-10-26 blocker register).

PP_MAX_MACROS was 1024 and add_macro() returned NULL silently when the table was full: the rest of the
`#define NAME BODY` line then leaked into the token stream as stray tokens ("expected declaration" at the
define's own line), and every later use of those names stayed unexpanded.  The ORCACDefs toolbox headers
(Types, GSOS, Quickdraw, Font, Memory, IntMath, Event, ProDOS, Locator, Control, Window, List, Scrap, Dialog,
Menu, ... as every GS/OS CDEV C source includes them) define well over a thousand macros, so any CDEV that
included Menu.h after them failed.

Checks: 5000 distinct macros all expand; a redefinition after the table has grown still replaces the
earlier body; a function-like macro defined past the old limit expands; `-E` emits no stray body tokens.

usage: test_preproc_macro_capacity.py --cc PATH
"""
import os
import subprocess
import sys
import tempfile

N = 5000


def main():
    cc = sys.argv[sys.argv.index("--cc") + 1]
    bad = 0

    def check(ok, what, extra=""):
        nonlocal bad
        print(f"{'PASS' if ok else 'FAIL'} {what}")
        if not ok:
            bad += 1
            if extra:
                print(extra)

    lines = [f"#define M{i} {i}" for i in range(N)]
    lines += ["#define LATE(a, b) ((a) + (b) + 7)",
              # redefinition after growth: a different body needs the #undef
              # (ORCA/C error 5, "cannot redefine a macro"; an error since CC-28)
              "#undef M10",
              "#define M10 10000",
              "int first = M0;", f"int last = M{N - 1};", "int mid = M2500;",
              "int redef = M10;", "int fn = LATE(1, 2);"]
    with tempfile.TemporaryDirectory(prefix="ppcap_") as tmp:
        src = os.path.join(tmp, "t.c")
        open(src, "w").write("\n".join(lines) + "\n")
        r = subprocess.run([cc, "-E", src], capture_output=True, text=True)
        toks = r.stdout.split()
        check(r.returncode == 0, "-E runs", r.stderr)
        text = " ".join(toks)
        check("int first = 0 ;" in text and f"int last = {N - 1} ;" in text and "int mid = 2500 ;" in text,
              "macros beyond the old 1024 limit expand")
        check("int redef = 10000 ;" in text, "a redefinition after growth replaces the body")
        check("int fn = ( ( 1 ) + ( 2 ) + 7 ) ;" in text, "a function-like macro past the old limit expands", text[-200:])
        check(toks[:4] == ["int", "first", "=", "0"] or toks[:2] == ["(", "a"] or toks[0] == "int",
              "no define body leaks into the token stream", " ".join(toks[:12]))
        r = subprocess.run([cc, "-S", src, "-o", os.path.join(tmp, "t.s")], capture_output=True, text=True)
        check(r.returncode == 0 and "error" not in r.stderr, "the unit compiles", r.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
