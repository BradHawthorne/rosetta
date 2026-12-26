#!/usr/bin/env python3
"""A resource type is a number: a #define'd type name is its value, and a template
applies to every spelling of that number.  Ledger REZ-04.

IIGS Rez has no built-in type names: Types.rez / TypesIIGS.r spell them with
`#define rMenuItem $800A`, and a source may define its own the same way
(Apple.Bowl/Read.Me.r: `#define rStyleBlock $8012 // copied from TypesIIGS.r`).

reziigs resolved a type name through its own table of Apple's names and, failing
that, gave every other name a placeholder type $FFF0, $FFEF, ... -- so
`#define rFoo $8100` / `type rFoo` / `resource rFoo` wrote the resource as type
$FFF0.  A template declared by number (`type $8101 { ... }`) was parsed and dropped,
so `resource $8101` took the untyped raw path (constants missing, every value a
word).

Checks: the #define'd name gives the type its value; a numeric declaration applies
to a numeric resource and to a name #define'd to the same number; a type name with
no value is refused, naming it.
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


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        def compile_r(src_text):
            src, out = os.path.join(td, "t.r"), os.path.join(td, "t.res")
            if os.path.exists(out):
                os.remove(out)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(src_text)
            r = subprocess.run([os.path.abspath(REZ), src, "-o", out], capture_output=True,
                               text=True, timeout=120, cwd=td)
            res = resources(open(out, "rb").read()) if r.returncode == 0 and os.path.exists(out) else {}
            return r, res

        r, res = compile_r("#define rFoo $8100\n"
                           "type rFoo { integer = 7; integer; };\n"
                           "resource rFoo (1) { 5 };\n"
                           "type $8101 { integer = 9; byte; };\n"
                           "resource $8101 (1) { 3 };\n"
                           "#define rBar $8101\n"
                           "resource rBar (2) { 4 };\n")
        if r.returncode:
            fails.append("the fixture did not compile: " + (r.stdout + r.stderr).strip()[-200:])
        want = {(0x8100, 1): "07000500", (0x8101, 1): "090003", (0x8101, 2): "090004"}
        for key, hx in want.items():
            got = res.get(key)
            if got != bytes.fromhex(hx):
                fails.append("type $%04X id %d should be %s, got %s"
                             % (key[0], key[1], hx, "missing" if got is None else got.hex()))
        stray = sorted("$%04X" % t for (t, _i) in res if t not in (0x8100, 0x8101))
        if stray:
            fails.append("resources written under placeholder types: " + ", ".join(stray))

        r, _ = compile_r("type rNope { integer; };\nresource rNope (1) { 1 };\n")
        if r.returncode == 0 or "rNope" not in (r.stdout + r.stderr):
            fails.append("a type name with no value should be refused, naming it: rc=%d %s"
                         % (r.returncode, (r.stdout + r.stderr).strip()[-200:]))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: resource types are numbers")
    return 0


if __name__ == "__main__":
    sys.exit(main())
