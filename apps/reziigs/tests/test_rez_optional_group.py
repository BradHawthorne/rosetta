#!/usr/bin/env python3
"""`optional NAME { ... }` groups and `$$optionalcount(NAME)`.  Ledger REZ-09.

TypesIIGS.r's rControlTemplate (the template every control resource uses):

    type rControlTemplate {
        integer = 3+$$optionalcount (Fields);   /* pCount */
        _mybase_ longint;                       /* ID */
        rect;
        switch {
        case CheckControl:
            key longint = 0x82000000;
            optional Fields { flags; moreFlags; refcon; titleRef; initial value;
                              color table ref; KeyEquiv; };
        ...

A body supplies a leading run of the optional fields; the rest are not written, and
pCount counts the fields that were.  The shipped GS/OS 6.0.1 SYSTEM/CDEVS/SETSTART
shows it.  A.U.G/CtlPanel/SetStartCDEV/SetStart.r:128

    resource rControlTemplate ($C1) { $000000C1, { 21, 54, 30, 285 },
        checkControl {{ $0000, $3002, $00000000, $C1, $0000 }}; };

is, in the shipped fork (32 bytes; colour table and KeyEquiv absent, pCount 3+5):

    08 00 C1 00 00 00 15 00 36 00 1E 00 1D 01 00 00 00 82 00 00 02 30 00 00 00 00 C1 00 00 00 00 00

and the pop-up (SetStart.r:114, six of seven fields) and static text (:157, four of six)
controls likewise.  The fixture below is the TypesIIGS.r declaration of those three
variants plus SimpleButtonControl with KeyEquiv; the expected bytes are the shipped ones.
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


SRC = r'''#define _mybase_
#define rControlTemplate $8004
#define KeyEquiv  array[1]{ char; char; _mybase_ word; _mybase_ word; }
#define fType2PopUp $0040
#define fCtlProcNotPtr $1000
#define RefIsResource $0002
type rControlTemplate {
    integer = 3+$$optionalcount (Fields);
    _mybase_ longint;
    rect;
    switch {
    case SimpleButtonControl:
        key longint = 0x80000000;
        optional Fields {
            _mybase_ integer; _mybase_ integer; _mybase_ longint;
            _mybase_ longint; _mybase_ longint; KeyEquiv;
        };
    case CheckControl:
        key longint = 0x82000000;
        optional Fields {
            _mybase_ integer; _mybase_ integer; _mybase_ longint;
            _mybase_ longint; integer; _mybase_ longint; KeyEquiv;
        };
    case statTextControl:
        key longint = 0x81000000;
        optional Fields {
            _mybase_ integer; _mybase_ integer; _mybase_ longint;
            _mybase_ longint; integer;
            integer leftJust, centerJust, fullJust, rightJust = -1;
        };
    case PopUpControl:
        key longint = 0x87000000;
        optional Fields {
            _mybase_ integer; _mybase_ integer; _mybase_ longint;
            integer; _mybase_ longint; integer; _mybase_ longint;
        };
    };
};
resource rControlTemplate (1) {
    1, {3,5,16,285},
    PopUpControl {{ fType2PopUp, fCtlProcNotPtr+RefIsResource+$0080, 0, 0, 1, 1 }}
};
resource rControlTemplate ($C1) {
    $000000C1, { 21, 54, 30, 285 },
    checkControl {{ $0000, $3002, $00000000, $C1, $0000 }};
};
resource rControlTemplate (2) {
    1, {3,1,32,195},
    StatTextControl { { 0, FctlProcNotPtr+RefIsResource, 0, 2 }}
};
resource rControlTemplate (5) {
    5, {50,130,0,0},
    SimpleButtonControl {{ 1, $1002, 0, 5, 0, {"\$0D","\$0D",0,0} }};
};
'''
WANT = {
    1: "0900 01000000 03000500 10001D01 00000087 4000 8210 00000000 0000 01000000 0100",
    0xC1: "0800 C1000000 15003600 1E001D01 00000082 0000 0230 00000000 C1000000 0000",
    2: "0700 01000000 03000100 2000C300 00000081 0000 0210 00000000 02000000",
    # pCount 3+6: all six fields, KeyEquiv one of them (char, char, word, word)
    5: "0900 05000000 32008200 00000000 00000080 0100 0210 00000000 05000000 00000000 0D0D 0000 0000",
}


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
            fails.append("the fixture did not compile: " + (r.stdout + r.stderr).strip()[-240:])
        for rid, hx in WANT.items():
            got = res.get((0x8004, rid))
            exp = bytes.fromhex(hx.replace(" ", ""))
            if got != exp:
                fails.append("rControlTemplate $%X should be %s, got %s"
                             % (rid, exp.hex(" ").upper(), "missing" if got is None else got.hex(" ").upper()))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: optional groups match the shipped SETSTART control templates")
    return 0


if __name__ == "__main__":
    sys.exit(main())
