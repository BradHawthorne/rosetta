#!/usr/bin/env python3
"""A `char` template field takes a one-character string.  Ledger REZ-03.

Rez's `char` is a single character, written as a string literal.  Apple's sources
give it that way in every rMenuItem:

    A.U.G/Installer/Installer.r:486   type rMenuItem { integer = 0; integer;
                                          char; char; integer = 0; integer; longInt; };
                              :1590   {CloseWItemID,"W","w", fTitleRefIsResource+fMenuDisabled, CloseWItemID;};
                              :1580   {DividingLineID,"","", ...}      (no key: both chars 0)

reziigs read `char` as a numeric byte, so every rMenuItem body was refused ("body does
not match its template"), which stopped Finder.rez and Installer.r.

The same bodies show that a constant field (`integer = 0`) takes no body value: Installer's
rMenuItem has seven fields, two of them constants, and five values.  reziigs let a constant
take the next body value, shifting every later field (the leading version word took the
item ID).

Checks: the constants are 0000 and the values land in their own fields; "W" -> 57; "" -> 00; a number still works; a two-character string is refused
with a message naming `char` (no silent truncation).
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
TYPE = ("#define rMenuItem $800A\n"
        "type rMenuItem { integer = 0; integer; char; char; integer = 0; integer; longInt; };\n")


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


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        def compile_r(body):
            src, out = os.path.join(td, "t.r"), os.path.join(td, "t.res")
            if os.path.exists(out):
                os.remove(out)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(TYPE + body)
            r = subprocess.run([os.path.abspath(REZ), src, "-o", out], capture_output=True,
                               text=True, timeout=120, cwd=td)
            res = resources(open(out, "rb").read()) if r.returncode == 0 and os.path.exists(out) else {}
            return r, res

        r, res = compile_r('resource rMenuItem (1) { 1, "W", "w", $8000, 1 };\n'
                           'resource rMenuItem (2) { 2, "", "", $0080, 2 };\n'
                           'resource rMenuItem (3) { 3, $51, $71, 0, 3 };\n')
        want = {1: "0000 0100 57 77 0000 0080 01000000",
                2: "0000 0200 00 00 0000 8000 02000000",
                3: "0000 0300 51 71 0000 0000 03000000"}
        if r.returncode:
            fails.append("the char bodies did not compile: " + (r.stdout + r.stderr).strip()[-200:])
        for rid, hx in want.items():
            got = res.get((0x800A, rid))
            exp = bytes.fromhex(hx.replace(" ", ""))
            if got is not None and got != exp:
                fails.append("rMenuItem %d should be %s, got %s" % (rid, exp.hex(" "), got.hex(" ")))
        r, _ = compile_r('resource rMenuItem (4) { 4, "WX", "w", 0, 4 };\n')
        if r.returncode == 0 or "char" not in (r.stdout + r.stderr):
            fails.append("a two-character string for a char field should be refused, naming char: rc=%d %s"
                         % (r.returncode, (r.stdout + r.stderr).strip()[-200:]))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: char fields take one-character strings")
    return 0


if __name__ == "__main__":
    sys.exit(main())
