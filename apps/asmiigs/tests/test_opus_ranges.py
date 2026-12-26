#!/usr/bin/env python3
"""Opus 5.6 audit (v3.0.1): silent value truncation in asmiigs and reziigs.

asmiigs: DC.W 70000, DC.B 300, LDA $123,S and STX $12345 must be diagnosed;
negative 16-bit values (DC.W -1) and in-range values stay valid.
reziigs: out-of-range field values and missing required fields are errors.

usage: test_opus_ranges.py --asmiigs PATH --reziigs PATH
"""
import argparse
import os
import subprocess
import sys
import tempfile

ap = argparse.ArgumentParser()
ap.add_argument("--asmiigs", required=True)
ap.add_argument("--reziigs", required=True)
a = ap.parse_args()
fails = 0


def check(label, ok, detail=""):
    global fails
    fails += not ok
    print(("PASS " if ok else "FAIL ") + label + ("" if ok else "  " + str(detail)))


with tempfile.TemporaryDirectory() as td:
    def asm(stmt):
        src = os.path.join(td, "t.s")
        obj = os.path.join(td, "t.bin")
        if os.path.exists(obj):
            os.remove(obj)
        open(src, "w").write("        %s\n        end\n" % stmt)
        r = subprocess.run([a.asmiigs, src, "-o", obj, "--format", "bin"],
                           capture_output=True, text=True, errors="replace")
        data = open(obj, "rb").read() if os.path.exists(obj) else b""
        return r.returncode, r.stdout + r.stderr, data

    for stmt in ("dc.w 70000", "dc.b 300", "lda $123,s", "lda ($123,s),y",
                 "stx $12345", "ldx $12345", "dc.w -32769", "dc.w 65536"):
        rc, out, _ = asm(stmt)
        check("asmiigs rejects %s" % stmt, rc != 0 and ("fit" in out), (rc, out[-200:]))
    for stmt, want in (("dc.w -1", b"\xff\xff"), ("dc.w -32768", b"\x00\x80"),
                       ("dc.w 65535", b"\xff\xff"), ("dc.b -1", b"\xff"),
                       ("dc.b 255", b"\xff"), ("stx -1", b"\x8e\xff\xff"),
                       ("lda $12345", b"\xaf\x45\x23\x01"), ("lda $12,s", b"\xa3\x12"),
                       ("sta $12345", b"\x8f\x45\x23\x01")):
        rc, out, data = asm(stmt)
        check("asmiigs accepts %s" % stmt, rc == 0 and data == want, (rc, data.hex(), out[-200:]))

    def rez(text):
        src = os.path.join(td, "t.r")
        out = os.path.join(td, "t.out")
        if os.path.exists(out):
            os.remove(out)
        open(src, "w").write(text)
        r = subprocess.run([a.reziigs, src, "-o", out, "-f", "binary"],
                           capture_output=True, text=True, errors="replace")
        data = open(out, "rb").read() if os.path.exists(out) else b""
        return r.returncode, r.stdout + r.stderr, data

    rc, out, _ = rez("#define X 100\ntype X { integer; };\nresource X (5) { 70000 };\n")
    check("reziigs rejects integer 70000", rc != 0 and "does not fit" in out, (rc, out[-200:]))
    rc, out, _ = rez("#define Y 101\ntype Y { byte a; };\nresource Y (5) { 300 };\n")
    check("reziigs rejects byte 300", rc != 0 and "does not fit" in out, (rc, out[-200:]))
    rc, out, _ = rez("#define Y 101\ntype Y { integer a; integer b; };\nresource Y (5) { 1 };\n")
    check("reziigs rejects a missing required field", rc != 0 and "missing" in out, (rc, out[-200:]))
    rc, out, data = rez("#define Y 101\ntype Y { integer a; };\nresource Y (5) { -1 };\n")
    check("reziigs accepts integer -1", rc == 0 and data.endswith(b"\xff\xff"), (rc, data.hex()))
    rc, out, data = rez("#define Y 101\ntype Y { integer = 7; integer b; };\nresource Y (5) { 1 };\n")
    check("reziigs still fills a defaulted field", rc == 0 and data.endswith(b"\x07\x00\x01\x00"),
          (rc, data.hex(), out[-200:]))

print("failures:", fails)
sys.exit(1 if fails else 0)
