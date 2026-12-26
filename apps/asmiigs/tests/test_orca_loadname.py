#!/usr/bin/env python3
"""An ORCA/APW object's LOADNAME is blank unless START names a load segment.  Ledger ASM-222.

Asm65816 2.1.0 FSntx START1 (lines 1333-1350) sets the load segment name to ten
blanks, or to the label in the START/DATA/PRIVATE/PRIVDATA operand (first 10
characters), and FKeep SKLNT writes it as the segment's LOADNAME.  Apple's
BusyBox load file, linked by APW from such objects, has a load segment named
ten blanks.  asmiigs --dialect-orca wrote each segment's own name (DATA and
PRIVATE: `main`).  MPW AsmIIGS objects are unchanged (ASM-103).
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

ORCA = ("main     start\n         jsl   d2\n         rtl\n         end\n"
        "d1       data\n         dc    i2'1'\n         end\n"
        "p1       private\n         rtl\n         end\n"
        "pd       privdata\n         dc    i2'2'\n         end\n"
        "named    start Overlay1\n         rtl\n         end\n"
        "longname start ABCDEFGHIJKLMN\n         rtl\n         end\n"
        "d2       data  DataSeg\n         dc    i2'3'\n         end\n")
EXPECT = {"main": b" " * 10, "d1": b" " * 10, "p1": b" " * 10, "pd": b" " * 10,
          "named": b"Overlay1  ", "longname": b"ABCDEFGHIJ", "d2": b"DataSeg   "}
MPW = "main     PROC EXPORT\n         rtl\n         ENDP\n         END\n"


def headers(path):
    d = open(path, "rb").read()
    out, off = {}, 0
    while off + 48 <= len(d):
        bc, = struct.unpack_from("<I", d, off)
        if bc == 0:
            break
        b = d[off:off + bc]
        dn, = struct.unpack_from("<H", b, 0x28)
        n = b[dn + 10]
        out[b[dn + 11:dn + 11 + n].decode("latin1")] = b[dn:dn + 10]
        off += bc
    return out


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        def assemble(text, name, extra):
            src, obj = os.path.join(tmp, name + ".asm"), os.path.join(tmp, name + ".omf")
            with open(src, "w", newline="\n") as f:
                f.write(text)
            r = run([a.asmiigs] + extra + [src, "-o", obj])
            return r, obj

        r, obj = assemble(ORCA, "orca", ["--dialect-orca"])
        check(r.returncode == 0, "ORCA source assembles", (r.stdout + r.stderr).strip())
        h = headers(obj) if r.returncode == 0 else {}
        for seg, want in EXPECT.items():
            check(h.get(seg) == want, "ORCA %s: LOADNAME %r" % (seg, want), repr(h.get(seg)))

        r, obj1 = assemble("main     start\n         rtl\n         end\nsub      start\n         rtl\n         end\n",
                           "one", ["--dialect-orca"])
        out = os.path.join(tmp, "one.s16")
        r = run([a.linkiigs, "--omf1", obj1, "-o", out])
        ok = r.returncode == 0 and os.path.exists(out)
        d = open(out, "rb").read() if ok else b""
        check(ok and len(d) > 64 and d[54:64] == b" " * 10,
              "--omf1 link names the load segment ten blanks, as APW's BusyBox",
              repr(d[54:64]) + " " + (r.stdout + r.stderr).strip()[:200])

        r, mobj = assemble(MPW, "mpw", [])
        check(r.returncode == 0 and headers(mobj).get("main") == b"main      ",
              "MPW PROC keeps LOADNAME main (ASM-103)", repr(headers(mobj)) if r.returncode == 0 else r.stderr)
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
