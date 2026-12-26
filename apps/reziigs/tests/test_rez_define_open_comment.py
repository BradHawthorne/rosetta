#!/usr/bin/env python3
"""A comment left open on a #define line ends with the line.  Ledger REZ-19.

A.U.G/CtlPanel/AppleShareCDEV/AppleShare.r, the volume-password dialog:

    #define rVPIcon     66
    #define rVPText3    67      /* "Password:"

    #define idVPOK      1
    ...
    #define idVPText3   7

    resource rWindParam1 (rVPDialog) {
        fAlert+fCtlTie,         /* note: invisible! */

The comment never closes on its line.  Read as C, it runs to the next close,
inside rWindParam1: the idVP* defines and the resource's header vanish and the
file does not compile.  Apple built the shipped CDEV from it (Disk_4
SYSTEM/CDEVS/APPLESHARE has its resource fork), so MPW Rez ends the comment
with the #define line.  reziigs refused the file ("rControlTemplate body does
not match its template").

Checks: after `#define kA 5 /* open`, the next defines and a resource that
follows (with a closed comment of its own) compile; resource IDs 5 and 7 hold
"a" and "b"; a comment that opens on an ordinary line still runs across lines.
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


SRC = '''#define rAlertString $8015
type rAlertString { string; };
#define kA\t5\t\t/* "Password:"

#define kB\t7
resource rAlertString (kA) {
\t"a"\t\t/* closed */
};
/* a comment on an ordinary line
   runs on */
resource rAlertString (kB) { "b" };
'''
WANT = {5: b"a", 7: b"b"}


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
        if len(res) != 2:
            fails.append("expected 2 resources, got %d" % len(res))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: a comment left open on a #define line ends with the line")
    return 0


if __name__ == "__main__":
    sys.exit(main())
