#!/usr/bin/env python3
"""A `switch` inside an array, labels per array element, `$$ArrayIndex`.  Ledger REZ-11.

A.U.G/Installer/Installer.r:766 declares the QuickDraw II picture as an array of
opcodes, each a `switch` case, and sizes a region from labels that exist once per
element:

    array OpCodes { switch {
        case Clip: key integer = $0001;
        ClipStart: integer = (ClipEnd[$$ArrayIndex(OpCodes)] - ClipStart[$$ArrayIndex(OpCodes)]) >> 3;
                   Rect;
                   hex string [$$Word(ClipStart[$$ArrayIndex(OpCodes)]) - 10];
        ClipEnd:
        case AppleReserved0024: key integer = $0024;
        AR24:      unsigned integer = (AR24End - AR24) / 8 - 2;   /* no index: this element */
                   hex string [$$Word(AR24)];
        AR24End:
        case FramePoly: ... integer = $$CountOf(framePoly) * 4 + 10; rect; array framePoly { point; };
        ...

reziigs refused the whole template: a label inside an array element was unmodelled, a
switch was emitted only at a template's top level, and one case it could not encode made
every case unusable.

Checks (bytes worked from the template's own arithmetic):
  * Clip twice, so ClipStart/ClipEnd resolve in their own element, forward reference
    included;
  * an unindexed label inside an element names that element's label;
  * $$CountOf of an array nested in an element counts that element's array;
  * an opcode whose case cannot be encoded is refused, by name, only when it is used,
    and an opcode with an unimplemented builtin is refused naming the builtin.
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


TYPE = r'''#define rPict $8100
type rPict {
    integer;
    array OpCodes {
        switch {
            case Clip:
                key integer = $0001;
ClipStart:      integer = (ClipEnd[$$ArrayIndex(OpCodes)] - ClipStart[$$ArrayIndex(OpCodes)]) >> 3;
                Rect;
                hex string [$$Word(ClipStart[$$ArrayIndex(OpCodes)]) - 10];
ClipEnd:
            case Line:
                key integer = $0020;
                Point; Point;
            case AppleReserved0024:
                key integer = $0024;
AR24:           unsigned integer = (AR24End - AR24) / 8 - 2;
                hex string [$$Word(AR24)];
AR24End:
            case FramePoly:
                key integer = $0090;
                integer = $$CountOf(framePoly) * 4 + 10;
                rect;
                array framePoly { point; };
            case Bits:
                key integer = $0091;
BitsLab:        integer;
                integer = $$BitField(BitsLab, 0, 13);
            case Deep:
                key integer = $0092;
                array inner { lab: integer; };
        };
    };
};
'''
GOOD = TYPE + r'''resource rPict (1) {
    7,
    {
        Clip {{1,2,3,4}, $"AABB"},
        Line {{5,6},{7,8}},
        AppleReserved0024 { $"CC" },
        Clip {{0,0,0,0}, ""},
        FramePoly {{1,1,2,2}, {{1,2},{3,4}}},
        FramePoly {{0,0,0,0}, {{5,6}}},
    };
};
'''
WANT = ("0700"
        "0100 0C00 0100020003000400 AABB"
        "2000 05000600 07000800"
        "2400 0100 CC"
        "0100 0A00 0000000000000000"
        "9000 1200 0100010002000200 01000200 03000400"
        "9000 0E00 0000000000000000 05000600")
DEEP = TYPE + 'resource rPict (2) { 7, { Line {{1,2},{3,4}}, Deep {{9}} } };\n'
BITS = TYPE + 'resource rPict (3) { 7, { Bits {5} } };\n'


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
            fails.append("the fixture did not compile: " + (r.stdout + r.stderr).strip()[-300:])
        got, exp = res.get((0x8100, 1)), bytes.fromhex(WANT.replace(" ", ""))
        if got != exp:
            fails.append("rPict 1 should be\n  %s\ngot\n  %s" % (
                exp.hex(" ").upper(), "missing" if got is None else got.hex(" ").upper()))
        for label, text, needles in (("Deep (label in a nested array)", DEEP, ("label", "array")),
                                     ("Bits ($$BitField)", BITS, ("BitField",))):
            r, _ = compile_r(text)
            msg = r.stdout + r.stderr
            if r.returncode == 0:
                fails.append("an element using %s should be refused" % label)
            elif not all(n.lower() in msg.lower() for n in needles):
                fails.append("the refusal of %s should name %s: %s" % (label, needles, msg.strip()[-200:]))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: switch in array, per-element labels and counts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
