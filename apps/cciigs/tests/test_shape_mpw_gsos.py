#!/usr/bin/env python3
"""--shape=mpw: a GS/OS call has MPW IIGS C's form and stores _toolErr.  Ledger CC-shape-gsos.

cciigs has two code shapes.  The default (--shape=ideal) picks each sequence by bytes and
cycles.  --shape=mpw picks the sequence MPW IIGS C emitted, so that Apple's shipped C products
can be rebuilt byte for byte; mpwmake passes it for `CIIgs`.  Both keep one ABI.

The first idiom under the flag is the GS/OS call.  Apple's FOLDERPRIV (Disk_4, code resource
$8018 id 1, offsets $2D..$45), for `FSTSpecific(&privParms);`:

    F4 bb bb     PEA  ^privParms         (bank word of the parameter block)
    F4 aa aa     PEA  privParms
    F4 33 20     PEA  $2033              (call number)
    A2 00 00     LDX  #$0000
    22 B0 00 E1  JSL  $E100B0            (stack-based GS/OS entry; GS/OS removes the 6 bytes)
    B0 03        BCS  +3
    A9 00 00     LDA  #$0000
    8F ll ll ll  STA  >_toolErr          (the error, or 0 when carry is clear)

Checks:
  - with --shape=mpw (at -O0 and -O2) the assembly has that sequence in order, and the object
    has the constant bytes F4 33 20 A2 00 00 22 B0 00 E1 B0 03 A9 00 00 8F;
  - _toolErr is imported once, with <Types.h> (which declares it) and without;
  - the default and --shape=ideal are byte-identical and keep the inline form, `JSL $E100A8`
    with the call number and block pointer inline, which is shorter;
  - an unknown --shape value is an error.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
INC = os.path.join(ROOT, "apps", "cciigs", "include", "orca")
failures = []

SRC = """#include <Types.h>
#include <GSOS.h>
struct { Word pCount; Word fileSysID; Word commandNum; } privParms;
Word r2;
void probe(void) {
    FSTSpecific(&privParms);
    if (_toolErr == 100) r2 = 1;
}
"""
# No header: the call is still the fact base's $2033, and nothing declares _toolErr.
SRC_BARE = """struct { int pCount; int fileSysID; int commandNum; } privParms;
int FSTSpecific(void *);
void probe(void) {
    FSTSpecific(&privParms);
}
"""
WANT = ["PEA ^PRIVPARMS", "PEA PRIVPARMS", "PEA $2033", "LDX #$0000", "JSL $E100B0",
        "BCS", "LDA #$0000", "STA >_TOOLERR"]
BYTES = bytes.fromhex("F43320A2000022B000E1B003A900008F")


def check(label, ok, detail=""):
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + ("" if ok else f"   {detail}"))
    if not ok:
        failures.append(label)


def norm(path):
    out = []
    for ln in open(path, encoding="utf-8"):
        ln = ln.split(";")[0].strip()
        if ln:
            parts = ln.split()
            if len(parts) >= 2 and parts[0].upper().startswith(("_GSE", "_ACV")):
                parts = parts[1:]          # the label on the STA line
            out.append(" ".join(parts).upper())
    return out


def main():
    if len(sys.argv) < 3:
        print("usage: test_shape_mpw_gsos.py CCIIGS ASMIIGS")
        return 77
    cc, asm = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    if not (os.path.exists(cc) and os.path.exists(asm)):
        print("tools not built")
        return 77
    with tempfile.TemporaryDirectory() as td:
        def compile_(name, src, *flags):
            c, s = os.path.join(td, name + ".c"), os.path.join(td, name + ".s")
            open(c, "w", encoding="ascii", newline="\n").write(src)
            r = subprocess.run([cc, "-S", "--std=c89", "-I", INC, *flags, "-o", s, c],
                               capture_output=True, text=True)
            return r, s

        for opt in ("-O0", "-O2"):
            r, s = compile_("mpw" + opt[1:], SRC, "--shape=mpw", opt)
            check(f"{opt} --shape=mpw compiles", r.returncode == 0, (r.stdout + r.stderr)[-300:])
            if r.returncode:
                continue
            lines = norm(s)
            at = next((i for i, ln in enumerate(lines) if ln == WANT[0]), -1)
            got = lines[at:at + len(WANT)] if at >= 0 else []
            ok = len(got) == len(WANT) and all(
                g == w or (w == "BCS" and g.startswith("BCS ")) for g, w in zip(got, WANT))
            check(f"{opt} the call is MPW's sequence, in order", ok, got or lines[-30:])
            check(f"{opt} no inline dispatch remains", not any("E100A8" in ln for ln in lines))
            check(f"{opt} _toolErr imported once",
                  sum(ln in ("EXTERN _TOOLERR", "IMPORT _TOOLERR") for ln in lines) == 1,
                  [ln for ln in lines if "_TOOLERR" in ln][:6])
            obj = os.path.join(td, "mpw" + opt[1:] + ".obj")
            ra = subprocess.run([asm, s, "-o", obj], capture_output=True, text=True)
            check(f"{opt} assembles", ra.returncode == 0 and os.path.exists(obj),
                  (ra.stdout + ra.stderr)[-300:])
            if os.path.exists(obj):
                check(f"{opt} object has Apple's bytes F4 33 20 ... A9 00 00 8F",
                      BYTES in open(obj, "rb").read())

        r, s = compile_("bare", SRC_BARE, "--shape=mpw")
        check("without <Types.h>: compiles", r.returncode == 0, (r.stdout + r.stderr)[-300:])
        if r.returncode == 0:
            lines = norm(s)
            check("without <Types.h>: _toolErr imported once",
                  sum(ln in ("EXTERN _TOOLERR", "IMPORT _TOOLERR") for ln in lines) == 1,
                  [ln for ln in lines if "_TOOLERR" in ln][:6])
            obj = os.path.join(td, "bare.obj")
            ra = subprocess.run([asm, s, "-o", obj], capture_output=True, text=True)
            check("without <Types.h>: assembles, with Apple's bytes",
                  ra.returncode == 0 and os.path.exists(obj) and BYTES in open(obj, "rb").read(),
                  (ra.stdout + ra.stderr)[-300:])

        rd, sd = compile_("dflt", SRC)
        ri, si = compile_("ideal", SRC, "--shape=ideal")
        check("default and --shape=ideal compile", rd.returncode == 0 and ri.returncode == 0,
              (rd.stderr + ri.stderr)[-300:])
        if rd.returncode == 0 and ri.returncode == 0:
            check("default equals --shape=ideal", open(sd, "rb").read() == open(si, "rb").read())
            lines = norm(sd)
            check("default keeps the inline dispatch",
                  "JSL $E100A8" in lines and not any("E100B0" in ln for ln in lines))

        r, _ = compile_("bad", SRC, "--shape=orca")
        check("an unknown --shape value is an error",
              r.returncode != 0 and "--shape" in (r.stdout + r.stderr), (r.stdout + r.stderr)[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
