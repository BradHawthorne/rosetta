#!/usr/bin/env python3
"""Opus 5.6 audit (v3.0.1): linkiigs --incremental must notice an object
rebuilt within the same second at the same size.

usage: test_opus_incremental.py --linkiigs PATH --asmiigs PATH
"""
import argparse
import os
import subprocess
import sys
import tempfile

ap = argparse.ArgumentParser()
ap.add_argument("--linkiigs", required=True)
ap.add_argument("--asmiigs", required=True)
a = ap.parse_args()
fails = 0


def check(label, ok, detail=""):
    global fails
    fails += not ok
    print(("PASS " if ok else "FAIL ") + label + ("" if ok else "  " + str(detail)))


def assemble(td, value):
    src = os.path.join(td, "m.s")
    obj = os.path.join(td, "m.o")
    open(src, "w").write("        dc.b $%02X\n        end\n" % value)
    r = subprocess.run([a.asmiigs, src, "-o", obj], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    return obj


with tempfile.TemporaryDirectory() as td:
    obj = assemble(td, 0x11)
    out = os.path.join(td, "out.omf")
    cmd = [a.linkiigs, "--incremental", "-o", out, obj]
    r = subprocess.run(cmd, capture_output=True, text=True)
    check("first incremental link succeeds", r.returncode == 0, r.stdout + r.stderr)
    first = open(out, "rb").read()
    st = os.stat(obj)
    r = subprocess.run(cmd, capture_output=True, text=True)
    check("unchanged inputs link again to the same output",
          r.returncode == 0 and open(out, "rb").read() == first, r.stdout + r.stderr)

    assemble(td, 0x22)
    os.utime(obj, ns=(st.st_atime_ns, st.st_mtime_ns))
    st2 = os.stat(obj)
    check("rebuilt object has the same size and mtime",
          st2.st_size == st.st_size and st2.st_mtime_ns == st.st_mtime_ns,
          (st.st_size, st2.st_size, st.st_mtime_ns, st2.st_mtime_ns))
    r = subprocess.run(cmd, capture_output=True, text=True)
    second = open(out, "rb").read()
    check("same-second same-size rebuild is re-linked",
          r.returncode == 0 and second != first and b"\x22" in second and
          "up-to-date" not in (r.stdout + r.stderr).lower(),
          (r.stdout + r.stderr, second.hex()))

print("failures:", fails)
sys.exit(1 if fails else 0)
