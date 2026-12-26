#!/usr/bin/env python3
"""tools/gen_sigdb.py runs offline against a header directory given as an argument.

The generator is an offline maintenance script (restored from rosetta v1 for
v3, 2026-12-15); it is not wired into the build and v3 does not vendor the
ORCACDefs headers.  This test feeds it a small synthetic header written here
(no vendor text) and checks the facts it extracts:
  - a toolbox inline call's number, toolset and function;
  - a GS/OS class-1 call;
  - a struct's field offsets and widths, including lowercase type names
    (the v1 case-sensitivity fix) and a multi-declarator line (DOC-14);
  - a record embedded by value takes that record's size, even when it is
    defined later; Longint is 4 bytes and GrafPort 170 (ROS-2, 2026-12-16);
  - a #define constant;
  - the generated header passes scripts/check_sigdb_no_vendor_text.py.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "tools", "gen_sigdb.py")
CHECK = os.path.join(ROOT, "scripts", "check_sigdb_no_vendor_text.py")

HDR = """\
#define kTestConst 0x1234
extern pascal Word TestCall(Pointer, Word) inline(0x2A0E, dispatcher);
#define TestOpenGS(pBlock) PDosInt(0x2010, pBlock)
typedef struct TestRec {
    word count;
    Long size;
    Byte a, b;
    char *first, *second;
    Byte name[4];
} TestRec, *TestRecPtr;
typedef struct OuterRec {
    Word n;
    InnerRec in;
    Longint e;
    GrafPort g;
    Word z;
} OuterRec;
typedef struct InnerRec {
    Word a;
    Long b;
} InnerRec, *InnerRecPtr;
"""

failures = []


def check(label, ok, detail=""):
    print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + detail) if detail else ""))
    if not ok:
        failures.append(label)


def main():
    with tempfile.TemporaryDirectory(prefix="gen_sigdb_") as td:
        hdir = os.path.join(td, "defs")
        os.mkdir(hdir)
        with open(os.path.join(hdir, "test.h"), "w", encoding="ascii", newline="\n") as fh:
            fh.write(HDR)
        tsv = os.path.join(td, "out", "sigdb.tsv")
        hdr = os.path.join(td, "out", "sigdb_gen.h")
        r = subprocess.run([sys.executable, GEN, hdir, "--tsv", tsv, "--header", hdr],
                           capture_output=True, text=True, timeout=60)
        check("generator exits 0", r.returncode == 0, (r.stdout + r.stderr).strip()[-300:])
        if r.returncode != 0:
            print("FAIL")
            return 1
        rows = open(tsv, encoding="utf-8").read()
        check("toolbox call row", "TOOL\t0x0E\t0x2A\t0x2A0E\tTestCall\tW2\tPTR4,W2" in rows)
        check("GS/OS call row", "GSOS\t0x21\t-\t0x2010\tTestOpenGS" in rows)
        h = open(hdr, encoding="utf-8").read()
        for frag in ('{ "word", "count", 0, 2 }', '{ "Long", "size", 2, 4 }',
                     '{ "Byte", "a", 6, 1 }', '{ "Byte", "b", 7, 1 }',
                     '{ "char*", "first", 8, 4 }', '{ "char*", "second", 12, 4 }',
                     '{ "Byte", "name", 16, 4 }', '{ "TestRec", 20, 7,',
                     # ROS-2: a record embedded by value (defined later in the file),
                     # gsos.h's Longint, and GrafPort (quickdraw.h portSize $AA).
                     '{ "InnerRec", "in", 2, 6 }', '{ "Longint", "e", 8, 4 }',
                     '{ "GrafPort", "g", 12, 170 }', '{ "Word", "z", 182, 2 }',
                     '{ "OuterRec", 184, 5,'):
            check("struct fact " + frag, frag in h)
        check("constant", '{ "kTestConst", 4660L }' in h)
        c = subprocess.run([sys.executable, CHECK, "--header", hdr],
                           capture_output=True, text=True, timeout=60)
        check("check_sigdb_no_vendor_text passes", c.returncode == 0,
              (c.stdout + c.stderr).strip()[-300:])
        r2 = subprocess.run([sys.executable, GEN, os.path.join(td, "missing")],
                            capture_output=True, text=True, timeout=60, cwd=td)
        check("a missing headers directory is an error", r2.returncode == 2)
    if failures:
        print("%d check(s) failed" % len(failures))
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
