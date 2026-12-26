#!/usr/bin/env python3
"""A #define whose body is a fieldspec, `array[n]`, and arrays inside a template.  Ledger REZ-08.

TypesIIGS.r:727 defines the control key-equivalent record as a text macro and uses it
as a field of rControlTemplate's variants:

    #define KeyEquiv  array[1]{ char; char; _mybase_ word; _mybase_ word; }
    ...
        optional Fields { ...; _mybase_ longint; KeyEquiv; };

and the bodies give it as one brace group (ToolBoxMisc/Teach/teach.r:544):

    {"\\$0D","\\$0D",0,0}

reziigs had no text-macro expansion (a name defined as a fieldspec was an unknown
field), refused `array[n]`, and emitted arrays only at the top level of a template,
consuming every closing brace that followed.

Checks: the macro expands where a field is expected; `array[1]` takes exactly one
element and refuses two; the array's group closes with its own brace, so the fields
after it still take their values; a top-level counted array is unchanged.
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


HEAD = r'''#define _mybase_
#define KeyEquiv  array[1]{ char; char; _mybase_ word; _mybase_ word; }
#define rK $8100
type rK { integer; KeyEquiv; integer; };
#define rL $8101
type rL { integer = $$Countof(Items); array Items { integer; }; };
'''
GOOD = HEAD + r'''resource rK (1) { 1, {"\$0D","\$0D",2,3}, 4 };
resource rL (1) { {7; 8; 9} };
'''
WANT = {(0x8100, 1): "0100" "0D0D" "0200" "0300" "0400",
        (0x8101, 1): "0300" "0700" "0800" "0900"}
TWO = HEAD + 'resource rK (2) { 1, {"a","A",0,0; "b","B",0,0}, 4 };\n'


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    fails = []
    with tempfile.TemporaryDirectory() as td:
        def compile_r(text):
            src, out = os.path.join(td, "t.r"), os.path.join(td, "t.res")
            if os.path.exists(out):
                os.remove(out)
            with open(src, "w", encoding="ascii", newline="\n") as fh:
                fh.write(text)
            r = subprocess.run([os.path.abspath(REZ), src, "-o", out], capture_output=True,
                               text=True, timeout=120, cwd=td)
            res = resources(open(out, "rb").read()) if r.returncode == 0 and os.path.exists(out) else {}
            return r, res

        r, res = compile_r(GOOD)
        if r.returncode:
            fails.append("the fixture did not compile: " + (r.stdout + r.stderr).strip()[-200:])
        for key, hx in WANT.items():
            got = res.get(key)
            if got != bytes.fromhex(hx):
                fails.append("type $%04X id %d should be %s, got %s"
                             % (key[0], key[1], hx, "missing" if got is None else got.hex().upper()))
        r, _ = compile_r(TWO)
        if r.returncode == 0:
            fails.append("array[1] given two elements should be refused")
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: macro fieldspecs and array[n] encode")
    return 0


if __name__ == "__main__":
    sys.exit(main())
