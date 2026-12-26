#!/usr/bin/env python3
"""Resource attribute keywords set the IIGS Resource Manager's attribute bits.

Apple's values, GSToolbox/ResourceMgr/Resource.a (resource bits) and the Memory Manager
attributes the resource attribute word carries (resMemAttr $C31C):

    attrLocked $8000  attrFixed $4000  purge level $0100/$0200/$0300 (bits 8-9)
    resConverter $0800  resAbsLoad $0400  resProtected $0080  resPreLoad $0040
    resChanged $0020  attrNoCross $0010  attrNoSpec $0008  attrPage $0004

Measured on the shipped GS/OS 6.0.1 forks:
  * SYSTEM/CDEVS/SETSTART: SetStart.r's `rPString (75, noCrossBank)` has attribute $0010.
  * SYSTEM/FINDER: about.rez's `rIcon (..., Preload, noSpecialMemory)` is $0048, and
    main.rez's `rCString (2, locked, fixed, nocrossbank, preload, noSpecialMemory)` is $C058.

reziigs had noSpecialMemory as $0800 (the converter bit), purgeable1/2/3 as $0000/$0100/$0200,
absload $0100, converter $0400, pageAligned $1000, and did not know `nocrossbank` (warned
"flag NOT applied") or `nonpurgeable` (adu.rii).
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")

SRC = """type $8006 { pstring; };
resource $8006 (1, noCrossBank) { "a" };
resource $8006 (2, Preload, noSpecialMemory) { "b" };
resource $8006 (3, locked, fixed, nocrossbank, preload, noSpecialMemory) { "c" };
resource $8006 (4, preload, nonpurgeable) { "d" };
resource $8006 (5, purgeable1) { "e" };
resource $8006 (6, purgeable2) { "f" };
resource $8006 (7, purgeable3) { "g" };
resource $8006 (8, converter) { "h" };
resource $8006 (9, absload) { "i" };
resource $8006 (10, protected) { "j" };
resource $8006 (11, pageAligned) { "k" };
resource $8006 (12) { "l" };
"""
WANT = {1: 0x0010, 2: 0x0048, 3: 0xC058, 4: 0x0040, 5: 0x0100, 6: 0x0200, 7: 0x0300,
        8: 0x0800, 9: 0x0400, 10: 0x0080, 11: 0x0004, 12: 0x0000}


def attrs(blob):
    """(type, id) -> attribute word, from an IIGS resource fork's map index."""
    tomap = struct.unpack_from("<I", blob, 4)[0]
    to_index = struct.unpack_from("<H", blob, tomap + 14)[0]
    used = struct.unpack_from("<I", blob, tomap + 24)[0]
    out, p = {}, tomap + to_index
    for _ in range(used):
        typ, rid, _off, attr = struct.unpack_from("<HIIH", blob, p)
        p += 20
        if typ:
            out[(typ, rid)] = attr
    return out


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    with tempfile.TemporaryDirectory() as td:
        src, out = os.path.join(td, "t.r"), os.path.join(td, "t.res")
        with open(src, "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(REZ), src, "-o", out], capture_output=True, text=True,
                           timeout=120, cwd=td)
        if r.returncode or not os.path.exists(out):
            print("FAIL: the fixture did not compile: " + (r.stdout + r.stderr)[-300:])
            return 1
        got = attrs(open(out, "rb").read())
    fails = []
    if "unknown resource attribute" in r.stderr:
        fails.append("an attribute keyword was not recognised: " + r.stderr.strip()[-200:])
    for rid, want in WANT.items():
        a = got.get((0x8006, rid))
        if a != want:
            fails.append("resource %d attribute should be $%04X, got %s"
                         % (rid, want, "missing" if a is None else "$%04X" % a))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: resource attribute keywords set Apple's bits")
    return 0


if __name__ == "__main__":
    sys.exit(main())
