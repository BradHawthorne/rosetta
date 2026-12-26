#!/usr/bin/env python3
"""`\\$hh` inside a Rez string is the byte hh.  Ledger REZ-06.

Rez strings take `\\$hh` and `\\0xhh` for a hex byte.  `\\$hh` is the form Apple's
sources use most (445 times in the corpus string literals, against 132 `\\0xhh`):
TypesIIGS.r's TextBox2 defines (`#Define TBStyleOutline "\\$01S\\$08\\$00"`),
ToolBoxMisc/Teach/teach.r's alert strings (`"\\$00\\$19\\$00\\$A0..."`), adu.rii.

reziigs decoded `\\0xhh` but not `\\$hh`: an unknown escape kept its character, so
"\\$00" became the three bytes `24 30 30` ("$00") -- wrong bytes, rc 0.

Checks: \\$00 \\$19 \\$A0 \\$ff decode; `\\$` is followed by exactly two hex digits
("\\$412" is 41 then "2"); \\0x41 still works.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")


def resources(blob):
    tomap = struct.unpack_from("<I", blob, 4)[0]
    to_index = struct.unpack_from("<H", blob, tomap + 14)[0]
    used = struct.unpack_from("<I", blob, tomap + 24)[0]
    out, p = {}, tomap + to_index
    for _ in range(used):
        typ, rid, off, _attr, size = struct.unpack_from("<HIIHI", blob, p)
        p += 20
        if typ:
            out[(typ, rid)] = blob[off:off + size]
    return out


SRC = r'''#define rAS $8015
type rAS { string; };
resource rAS (1) { "\$00\$19\$A0\$ffx" };
resource rAS (2) { "\$412" };
resource rAS (3) { "\0x41\$42" };
'''
WANT = {1: "0019A0FF78", 2: "4132", 3: "4142"}


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        src, out = os.path.join(td, "t.r"), os.path.join(td, "t.res")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(REZ), src, "-o", out], capture_output=True,
                           text=True, timeout=120, cwd=td)
        res = resources(open(out, "rb").read()) if r.returncode == 0 and os.path.exists(out) else {}
        if r.returncode:
            fails.append("the fixture did not compile: " + (r.stdout + r.stderr).strip()[-200:])
        for rid, hx in WANT.items():
            got = res.get((0x8015, rid))
            if got != bytes.fromhex(hx):
                fails.append("string %d should be %s, got %s"
                             % (rid, hx, "missing" if got is None else got.hex().upper()))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: \\$hh escapes decode")
    return 0


if __name__ == "__main__":
    sys.exit(main())
