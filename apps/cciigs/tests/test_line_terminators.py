#!/usr/bin/env python3
"""A C source's line terminator (LF, CRLF or a lone CR) must not change what cciigs does with it.

Source of the rule: ORCA/C reads text files whose lines end in CR (the GS/OS and classic Mac convention) and the
GSOS 6.0.1 tree stores every C file that way (`file` shows no LF in any of them).  A scanner that only knows LF reads
a CR-only file as ONE line: a `//` comment swallows the rest of the file, `#define` and `#include` run to the end of
the file, and the module comes out empty with exit 0 -- the "16 clean C roots" of the corpus sweep were all empty
modules for exactly that reason.

The invariant is phase 1 of translation: the three terminators are the same character.  So for one fixture, written
with each terminator, we require
  * byte-identical assembly output (the fixture uses every line-sensitive construct: a `//` comment, a `/* */` comment
    spanning lines, a backslash-newline splice in a macro and in a string, `#define`/`#if`/`#include` of a header that
    has the SAME terminator, `__LINE__`);
  * the same diagnostic line number for an error on a known line;
  * a mixed file (LF, CRLF and CR in one file) too, since archives get edited by tools with different conventions.
The LF output must also contain the fixture's function, so an empty module cannot satisfy the comparison.
usage: test_line_terminators.py --cciigs PATH
"""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HEADER = ["#define HVAL 7", "// header comment", "int hfun(void) { return HVAL; }"]
SOURCE = [
    '#include "h.h"',
    "// a line comment that must end at its own line",
    "/* a block comment",
    "   over two lines */",
    "#define TWO 1 + \\",
    "  1",
    "#if HVAL == 7",
    "int ok = TWO;",
    "#else",
    "int ok = 99;",
    "#endif",
    'char msg[] = "ab\\',
    'cd";',
    "int line_of_next = __LINE__;",
    "int f(void) { return ok + hfun(); }",
]
ERROR_SOURCE = ["int a;", "// comment", "int g(void) { return undeclared_name; }", "int b;"]


def text(lines, eol):
    return eol.join(lines) + eol


def mixed(lines):
    eols = ["\n", "\r\n", "\r"]
    return "".join(l + eols[i % 3] for i, l in enumerate(lines))


def compile_c(cc, directory, files, name="t.c"):
    for fname, data in files.items():
        (directory / fname).write_bytes(data.encode("latin-1"))
    out = directory / "o.s"
    if out.exists():
        out.unlink()
    p = subprocess.run([cc, "-S", "-I", str(directory), "-o", str(out), str(directory / name)],
                       capture_output=True, text=True)
    return p.returncode, (out.read_text() if out.exists() else ""), p.stdout + p.stderr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cciigs", required=True)
    cc = ap.parse_args().cciigs
    failures = []
    with tempfile.TemporaryDirectory(prefix="cc-eol-") as td:
        d = Path(td)
        results = {}
        for label, eol in (("LF", "\n"), ("CRLF", "\r\n"), ("CR", "\r")):
            rc, asm, msg = compile_c(cc, d, {"h.h": text(HEADER, eol), "t.c": text(SOURCE, eol)})
            results[label] = (rc, asm, msg)
        rc, asm, msg = compile_c(cc, d, {"h.h": mixed(HEADER), "t.c": mixed(SOURCE)})
        results["mixed"] = (rc, asm, msg)
        lf_rc, lf_asm, lf_msg = results["LF"]
        if lf_rc != 0 or "hfun" not in lf_asm or "ok" not in lf_asm:
            failures.append("LF fixture did not compile to a module with its functions: rc=%s %s" % (lf_rc, lf_msg[:200]))
        for label in ("CRLF", "CR", "mixed"):
            rc, asm, msg = results[label]
            if rc != 0:
                failures.append("%s: exit %d: %s" % (label, rc, msg[:200]))
            elif asm != lf_asm:
                failures.append("%s: assembly differs from the LF output (%d vs %d bytes)" % (label, len(asm), len(lf_asm)))
        # a diagnostic names the same line whatever the terminator
        lines = {}
        for label, eol in (("LF", "\n"), ("CRLF", "\r\n"), ("CR", "\r")):
            rc, asm, msg = compile_c(cc, d, {"t.c": text(ERROR_SOURCE, eol)})
            m = re.search(r"t\.c:(\d+)", msg)
            lines[label] = (rc != 0, m.group(1) if m else None)
        if lines["LF"] != (True, "3"):
            failures.append("LF error fixture: expected a failure at line 3, got %r" % (lines["LF"],))
        for label in ("CRLF", "CR"):
            if lines[label] != lines["LF"]:
                failures.append("%s: diagnostic %r, LF gives %r" % (label, lines[label], lines["LF"]))
    for f in failures:
        print("FAIL:", f)
    if not failures:
        print("PASS: LF, CRLF, CR and mixed line terminators give identical output and diagnostics")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())