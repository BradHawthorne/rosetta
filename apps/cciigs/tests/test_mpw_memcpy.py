#!/usr/bin/env python3
"""An undeclared memcpy under --shape=mpw is MPW IIGS C's call.  Ledger CC-mpw-memcpy.

FolderPriv.c calls memcpy without <string.h>: in C89 that is `extern int memcpy();`, and its
arguments go as their promoted types.  Apple's FOLDERPRIV (getPath, $0EBC and $0ED9) shows MPW
IIGS C's call:

    LDA [$F2] / CLC / ADC #$0002 / PHA          the length, one word
    PEI ($F4) / PEI ($F2)                        source
    PEI ($F0) / PEI ($EE)                        destination
    JSL memcpy / PLY x5                          10 bytes, the caller removes them

cciigs took every memcpy for its builtin ~memcpy32, whose length is a long: LDX #$0000 / PHX /
PHA and six PLYs.  Under --shape=mpw an undeclared memcpy whose length promotes to a 16-bit int
now calls the owned runtime's ~memcpy (rt_core2.s: dst(4) src(4) n(2), caller removes 10 bytes,
MPW's memcpy's contract).  A declared memcpy, a long length, and the default shape keep
~memcpy32.

Checks: the call's shape in the assembly in each of those cases; values in the simulator with
--shape=mpw and without.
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

IMPLICIT = """char dst[20];
char src[20] = "abcdefghij";
unsigned n = 5;
int cpw(void) { memcpy(dst, src, n); return dst[4]; }
int cpc(void) { memcpy(&dst[2], ":xy", 3); return dst[3]; }
long ln = 4;
int cpl(void) { memcpy(dst, src + 1, ln); return dst[3]; }
"""
DECLARED = ("typedef unsigned long size_t;\n"
            "void *memcpy(void *, const void *, size_t);\n" + IMPLICIT)

CASES = [("cpw()", ord('e')), ("cpc()", ord('x')), ("cpl()", ord('e')), ("dst[0]", ord('b'))]
VAL = ("unsigned long *const o = (unsigned long *)0x14000;\n" + IMPLICIT +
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


def compile_s(cc, td, src, opt):
    c, s = os.path.join(td, "m.c"), os.path.join(td, "m.s")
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
        t = compile_s(cc, td, IMPLICIT, "--shape=mpw")
        w = func(t, "cpw")
        check("cpw, MPW shape: JSL ~memcpy, not ~memcpy32", "JSL ~memcpy\n" in w + "\n" and
              "~memcpy32" not in w, w[-600:])
        check("cpw: the length pushed as one word (no LDX #$0000 / PHX before it)",
              re.search(r"LDX #\$0000\s+PHX", w) is None, w[-600:])
        check("cpw: the caller removes 10 bytes (5 PLY)",
              len(re.findall(r"\bPLY\b", w.split("JSL ~memcpy")[-1].split("TSC")[0])) == 5
              if "JSL ~memcpy" in w else False, w[-400:])
        pc = func(t, "cpc")
        check("cpc, constant length: PEA $0010-style one-word push (PEA $0003), JSL ~memcpy",
              "PEA $0003" in pc and "JSL ~memcpy\n" in pc + "\n", pc[-600:])
        lg = func(t, "cpl")
        check("cpl, long length: ~memcpy32 kept", "~memcpy32" in lg, lg[-400:])
        t = compile_s(cc, td, DECLARED, "--shape=mpw")
        check("declared memcpy, MPW shape: ~memcpy32 kept",
              "~memcpy32" in func(t, "cpw"), func(t, "cpw")[-400:])
        t = compile_s(cc, td, IMPLICIT, None)
        check("default shape: ~memcpy32 kept", "~memcpy32" in func(t, "cpw"),
              func(t, "cpw")[-400:])

    case = {"name": "mpw_memcpy_values", "lang": "c", "runtime": True, "load": 0x2000,
            "cflags": ["--std=c89"],
            "src": VAL, "asserts": ASSERTS}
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
