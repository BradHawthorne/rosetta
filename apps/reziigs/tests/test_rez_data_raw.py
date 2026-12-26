#!/usr/bin/env python3
"""`data TYPE (ID) { $"..." };` is raw bytes even when TYPE has a template.  Ledger REZ-05.

Rez's `data` statement gives a resource's bytes literally; the type's template is
not used.  ToolBoxMisc/ReadMeFiles/{Read.Me,Shortcuts,Whats.New}.r include
TypesIIgs.r (which declares rStyleBlock) and then give the style block as DeRez hex:

    data rStyleBlock (0x1) {
        $"0000 3A00 0000 0000 0000 5902 0000 0000"
        ...

reziigs sent `data` through the `resource` path, which applied the rStyleBlock
template to the hex and refused the body ("does not match its template").  In a
#included file `data` was not dispatched at all.

Checks: `data` of a templated type emits exactly its bytes; the same from a
#included file; `resource` of that type still uses the template.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
TYPE = "#define rThing $8100\ntype rThing { integer = 0; integer; longint; };\n"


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
        with open(os.path.join(td, "inc.r"), "w", encoding="ascii", newline="\n") as fh:
            fh.write('data rThing (3) {\n\t$"0102 0304"\n\t$"05"\n};\n')
        src, out = os.path.join(td, "t.r"), os.path.join(td, "t.res")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(TYPE + 'data rThing (1) {\n\t$"AABB CCDD EE"\n};\n'
                     '#include "inc.r"\n'
                     'resource rThing (2) { 5, 6 };\n')
        r = subprocess.run([os.path.abspath(REZ), "-I", td, src, "-o", out], capture_output=True,
                           text=True, timeout=120, cwd=td)
        res = resources(open(out, "rb").read()) if r.returncode == 0 and os.path.exists(out) else {}
        if r.returncode:
            fails.append("the fixture did not compile: " + (r.stdout + r.stderr).strip()[-200:])
        want = {1: "AABBCCDDEE", 3: "0102030405", 2: "0000050006000000"}
        for rid, hx in want.items():
            got = res.get((0x8100, rid))
            if got != bytes.fromhex(hx):
                fails.append("rThing %d should be %s, got %s"
                             % (rid, hx, "missing" if got is None else got.hex().upper()))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: data statements are raw bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
