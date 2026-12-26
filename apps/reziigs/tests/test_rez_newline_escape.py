#!/usr/bin/env python3
"""`\\n` in a Rez string is $0D, the IIGS return.  Ledger REZ-10.

reziigs decoded `\\n` as the host C newline, $0A.  Two shipped GS/OS 6.0.1 resource
forks show Apple's Rez writing $0D:

  * SYSTEM/SYSTEM.SETUP/EASYMOUNT rComment 1, from A.U.G/Finder/EasyMount/EasyMount.rii:101
        "by Dave ... Lyons\\n" "and Jim ... Murphy\\n"  ->  ... 6E 73 0D 61 6E 64 ...
  * SYSTEM/SYSTEM.SETUP/SYS.RESOURCES alert $07FF0099, from
    GSToolbox/Sys.Resources/sys.resources.r:1190
        "\\n\\n"                                      ->  ... 2E 0D 0D 38 30 30 ...

The IIGS text tools, LineEdit and TextEdit, break lines at $0D; a $0A shows as a
glyph or is ignored.  `\\r` has no user in the corpus outside comments, so no shipped
byte pins it, and it is left as it was.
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


SRC = r'''#define rComment $802A
#define rPString $8006
type rComment { string; };
type rPString { pstring; };
resource rComment (1) { "Lyons\n" "and\n\n" };
resource rPString (1) { "a\nb\tc" };
'''
WANT = {(0x802A, 1): b"Lyons\x0dand\x0d\x0d",
        (0x8006, 1): b"\x05a\x0db\x09c"}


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
        for key, want in WANT.items():
            got = res.get(key)
            if got != want:
                fails.append("type $%04X id %d should be %s, got %s"
                             % (key[0], key[1], want.hex(" ").upper(),
                                "missing" if got is None else got.hex(" ").upper()))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: \\n is $0D")
    return 0


if __name__ == "__main__":
    sys.exit(main())
