#!/usr/bin/env python3
"""A string-valued #define stands for its string in a resource body.  Ledger REZ-07.

TypesIIGS.r defines the TextBox2 formatting codes as strings:

    #Define TBStyleOutline  "\\$01S\\$08\\$00"
    #Define TBCenterJust    "\\$01J\\$01\\$00"
    #Define TBEndOfLine     "\\n"

and ToolBoxMisc/Teach/teach.r builds its alert strings from them, between literals:

    resource rAlertString (2) {
        "63/"
        "Teach does not support the Finder Print feature.  "
        "Your document will just be opened instead."
        TBEndOfLine
        "/^#6\\$00"
    };

reziigs skipped a string define, so the name was an unknown identifier and the body
was refused (register R-body, teach.r).

Checks: macros between literals join the run; a body that starts with a macro; a
define of two adjacent literals; a numeric define still works next to it.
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


SRC = r'''#define rAlertString $8015
type rAlertString { string; };
#Define TBCenterJust "\$01J\$01\$00"
#Define TBEndOfLine "\n"
#define TBTwo "a" "b"
#define kNum 3
resource rAlertString (1) {
	"63/"
	"Line one."
	TBEndOfLine
	"/^#6\$00"
};
resource rAlertString (2) { TBCenterJust "x" TBTwo };
resource rAlertString (kNum) { "z" };
'''
# `\n` (TBEndOfLine) is $0D, the IIGS return (REZ-10).
WANT = {1: b"63/Line one.\x0d/^#6\x00", 2: b"\x01J\x01\x00xab", 3: b"z"}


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
        for rid, want in WANT.items():
            got = res.get((0x8015, rid))
            if got != want:
                fails.append("rAlertString %d should be %r, got %r" % (rid, want, got))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: string #defines stand for their strings")
    return 0


if __name__ == "__main__":
    sys.exit(main())
