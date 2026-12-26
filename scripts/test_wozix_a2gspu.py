#!/usr/bin/env python3
"""stdlib/wozix/core/a2gspu.s and float.s assemble and link with v3's tools.

Both files were in rosetta v1/v2 and were restored for v3 on 2026-12-15 as
source only: no default build assembles or links them.  This gate keeps them
buildable: each assembles with no error, and the two objects link together
(float.s imports _gpu_present and _gpu_fp_op from a2gspu.s) into a load file
that linkiigs --verify accepts, and float.s's ~GF* names do not clash with the
default runtime's ~F* (checked with --rt).  It does not run them; the A2GSPU card they
drive is hardware.

usage: test_wozix_a2gspu.py --asmiigs PATH --linkiigs PATH
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORE = os.path.join(ROOT, "stdlib", "wozix", "core")

failures = []


def check(label, ok, detail=""):
    print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + detail) if detail else ""))
    if not ok:
        failures.append(label)


def run(*a, cwd=None):
    return subprocess.run([str(x) for x in a], capture_output=True, text=True,
                          timeout=120, cwd=cwd)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--rt", help="the default runtime object (stdlib rt.omf)")
    args = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="wozix_a2gspu_") as td:
        objs = []
        for name in ("a2gspu", "float"):
            obj = os.path.join(td, name + ".obj")
            r = run(args.asmiigs, os.path.join(CORE, name + ".s"), "-o", obj, cwd=td)
            out = (r.stdout + r.stderr).strip()
            check("%s.s assembles" % name, r.returncode == 0 and os.path.exists(obj), out[-300:])
            check("%s.s has no unresolved-reference warning" % name,
                  "External reference" not in out, out[-300:])
            objs.append(obj)
        if failures:
            print("%d check(s) failed" % len(failures))
            return 1
        load = os.path.join(td, "a2gspu.load")
        r = run(args.linkiigs, "--load-file", "-o", load, *objs, cwd=td)
        check("a2gspu.obj + float.obj link", r.returncode == 0,
              (r.stdout + r.stderr).strip()[-300:])
        if r.returncode == 0:
            v = run(args.linkiigs, "--verify", load, cwd=td)
            check("linkiigs --verify accepts the load file", v.returncode == 0,
                  (v.stdout + v.stderr).strip()[-300:])
        # float.s has its own single-precision ABI, so its entry points are ~GF*,
        # not the ~F* names of the cciigs float runtime (10-byte SANE slots).
        with open(objs[1], "rb") as fh:
            fobj = fh.read()
        check("float.obj defines ~GFADD", b"~GFADD" in fobj)
        clash = [n for n in (b"~FADD", b"~FSUB", b"~FMUL", b"~FDIV", b"~FABS", b"~FI2F", b"~FF2I")
                 if n in fobj]
        check("float.obj defines no cciigs runtime ~F* name", not clash, repr(clash))
        if args.rt:
            load2 = os.path.join(td, "with_rt.load")
            r = run(args.linkiigs, "--load-file", "-o", load2, *objs, args.rt, cwd=td)
            out = (r.stdout + r.stderr).strip()
            check("a2gspu.obj + float.obj link beside the default runtime",
                  r.returncode == 0 and "defined twice" not in out, out[-300:])
    if failures:
        print("%d check(s) failed" % len(failures))
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
