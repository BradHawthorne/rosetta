#!/usr/bin/env python3
"""`ReverseBytes { ... }` and `bitstring[n]` (TypesIIGS.r's rVersion).

Source of the layout: APW's TypesIIGS.r (Apple, 1992), which declares

    type rVersion {
        ReverseBytes {
            hex byte;                    // Major revision in BCD
            hex bitstring[4];            // Minor revision in BCD
            hex bitstring[4];            // Bug version
            hex byte development = 0x20, alpha = 0x40, beta = 0x60,
                     final = 0x80, release = 0xA0;   // Release stage
            hex byte;                    // Non-final release #
        };
        integer Region; pstring; pstring;
    };

and the Toolbox Reference's rVersion record, a long word whose four bytes are, from the high byte down: major
revision, minor and bug-fix nibbles, release stage, non-final release number.  A little-endian long with that value is
the bytes in REVERSE order of the declaration, which is what `ReverseBytes` says: the bytes of the enclosed fields are
written in reverse order.  The shipped sources use it as `{ 1, 1, 0, release, $00 }` (SetStart.r, teach.r), version
1.1.0, release -> the bytes 00 A0 10 01.

`bitstring[n]` is an n-bit field; consecutive bitstring fields fill a byte from its HIGH bits, and a run must end on a
byte boundary.  The compiler used to refuse the type by name ("ReverseBytes, which this compiler does not encode").

Checked by compiled bytes with a self-contained template.
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
# A IIGS resource type is a number (ledger REZ-04): the fixtures' type names
# are #defined, as Types.rez defines Apple's.
TYPE_DEFS = "#define rBad $8100\n#define rBits $8101\n#define rBits2 $8102\n#define rM $8103\n#define rRev $8104\n#define rRev2 $8105\n#define rVer $8106\n"


def main() -> int:
    if not REZ or not os.path.exists(REZ):
        print("SKIP: REZIIGS_BIN not set or missing")
        return 77
    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label, ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def compile_r(src):
            p = os.path.join(td, "t.r")
            out = os.path.join(td, "t.res")
            if os.path.exists(out):
                os.remove(out)
            with open(p, "w", encoding="ascii", newline="\n") as fh:
                fh.write(TYPE_DEFS + src)
            r = subprocess.run([REZ, "-v", p, "-o", out], capture_output=True, text=True, timeout=120, cwd=td)
            blob = open(out, "rb").read() if os.path.exists(out) else b""
            return r, blob

        def msg(r):
            return (r.stdout + r.stderr).strip()[-110:]

        version = ("type rVer {\n  ReverseBytes {\n    hex byte;\n    hex bitstring[4];\n    hex bitstring[4];\n"
                   "    hex byte development = 0x20, alpha = 0x40, beta = 0x60, final = 0x80, release = 0xA0;\n"
                   "    hex byte;\n  };\n  integer;\n  pstring;\n  pstring;\n};\n")
        # the shipped form of SetStart.r / teach.r: 1.1.0 release
        r, b = compile_r(version + 'resource rVer (1) { { 1, 1, 0, release, $00 }, 5, "SetStart", "Copyright" };\n')
        want = bytes.fromhex("00A01001") + bytes([5, 0]) + b"\x08SetStart" + b"\x09Copyright"
        check("rVersion 1.1.0 release -> 00 A0 10 01", r.returncode == 0 and want in b, "rc=%d %s" % (r.returncode, msg(r)))
        # every field distinct: major 2, minor 3, bug 4, beta, non-final 7
        r, b = compile_r(version + 'resource rVer (1) { { 2, 3, 4, beta, 7 }, 0, "a", "b" };\n')
        check("2.3.4 beta 7 -> 07 60 34 02", r.returncode == 0 and bytes.fromhex("07603402") + bytes([0, 0]) in b,
              "rc=%d %s" % (r.returncode, msg(r)))
        # BCD digits are plain 0..9 nibbles; a 4-bit field holds 0..15 only
        r, b = compile_r(version + 'resource rVer (1) { { 1, 16, 0, release, 0 }, 0, "a", "b" };\n')
        check("a value too wide for bitstring[4] is refused, naming the width",
              r.returncode != 0 and "bitstring" in (r.stdout + r.stderr), "rc=%d %s" % (r.returncode, msg(r)))

        # reversal spans field widths: integer 0x0102 then longint 0x03040506
        r, b = compile_r("type rRev { ReverseBytes { integer; longint; }; };\n"
                         "resource rRev (1) { { $0102, $03040506 } };\n")
        check("reversal runs over the whole group (word then long)",
              r.returncode == 0 and bytes.fromhex("030405060102") in b, "rc=%d %s" % (r.returncode, msg(r)))
        # fields outside the group keep their order; the group\x27s word 0203 is stored 03 02 and reversed to 02 03
        r, b = compile_r("type rRev2 { byte; ReverseBytes { integer; }; byte; };\n"
                         "resource rRev2 (1) { 1, { $0203 }, 4 };\n")
        check("fields outside the group are not reversed",
              r.returncode == 0 and bytes.fromhex("01" "0203" "04") in b, "rc=%d %s" % (r.returncode, msg(r)))

        # bitstring on its own: high bits first
        r, b = compile_r("type rBits { bitstring[3]; bitstring[5]; byte; };\nresource rBits (1) { 5, 17, 9 };\n")
        check("bitstring[3]=5, bitstring[5]=17 -> B1 (high bits first)",
              r.returncode == 0 and bytes.fromhex("B109") in b, "rc=%d %s" % (r.returncode, msg(r)))
        r, b = compile_r("type rBits2 { bitstring[1]; bitstring[7]; };\nresource rBits2 (1) { 1, 127 };\n")
        check("bitstring[1]=1, bitstring[7]=127 -> FF", r.returncode == 0 and b"\xff" in b, "rc=%d" % r.returncode)
        # a run that ends mid-byte is an error, not a silently padded byte
        r, b = compile_r("type rBad { bitstring[3]; byte; };\nresource rBad (1) { 5, 9 };\n")
        check("a bitstring run ending mid-byte is refused, naming the cause",
              r.returncode != 0 and "byte" in (r.stdout + r.stderr).lower() and "bit" in (r.stdout + r.stderr).lower(),
              "rc=%d %s" % (r.returncode, msg(r)))

        # `#define Region verUS, verFrance, ...` used as `integer Region;` (TypesIIGS.r): the macro is an enum list
        defs = "#define Cty us, fr, uk = 5, de\ntype rM { integer Cty; };\n"
        r, b = compile_r(defs + "resource rM (1) { fr };\nresource rM (2) { uk };\nresource rM (3) { de };\n")
        check("an enum-list #define used as a field's names: fr=1, uk=5, de=6 (auto-increment after `= 5`)",
              r.returncode == 0 and bytes.fromhex("0100") in b and bytes.fromhex("0500") in b and bytes.fromhex("0600") in b,
              "rc=%d %s" % (r.returncode, msg(r)))
        r, b = compile_r(defs + "resource rM (1) { xx };\n")
        check("a name outside the list is refused", r.returncode != 0, "rc=%d" % r.returncode)
        r, b = compile_r("#define Cty us, fr\ntype rM { integer Cty; };\nresource rM (1) { Cty };\n")
        check("the list macro itself is not a number", r.returncode != 0, "rc=%d" % r.returncode)
    for f in failures:
        print("FAIL:", f)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())