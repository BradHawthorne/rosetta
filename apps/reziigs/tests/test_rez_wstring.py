#!/usr/bin/env python3
"""A `wstring` field is a word-length-prefixed string: a 2-byte little-endian count, then the bytes.  Ledger REZ-17.

A.U.G/Installer/Installer.r (under `-d SystemSoftware`, as its MakeFile builds Installer.Res):

    type rDiskNames { integer = $$Countof(StringArray); array StringArray { wstring; }; };
    resource rDiskNames (1) { { FirstDisk,SecondDisk,ThirdDisk,FourthDisk,FifthDisk; }; };

with the names ":Install", ":SystemTools1", ":SystemTools2", ":Fonts", ":synthLAB".  Apple's
shipped Installer resource fork (Disk_1 INSTALLER, type $0002 id 1, 61 bytes) is

    05 00  08 00 ":Install"  0D 00 ":SystemTools1"  0D 00 ":SystemTools2"  06 00 ":Fonts"
    09 00 ":synthLAB"

so the prefix is two bytes, low byte first, counts the characters alone, and there is no
terminator or padding.  REZ-01 kept `wstring` refused because its framing had not been
measured; this is the measurement.  The make sweep's Installer row stopped on it.

Checks: that resource compiles to Apple's 61 bytes; an empty wstring is `00 00`; `wstring[n]`
(fixed length, not measured) is still refused, naming wstring.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

REZ = os.environ.get("REZIIGS_BIN")
TYPE = ("#define rDiskNames 0x0002\n"
        "type rDiskNames {\n\tinteger = $$Countof(StringArray);\n"
        "\t\tarray StringArray {\n\t\t\twstring;\n\t\t};\n};\n")
APPLE = bytes.fromhex(
    "0500" "0800" + b":Install".hex() + "0d00" + b":SystemTools1".hex() +
    "0d00" + b":SystemTools2".hex() + "0600" + b":Fonts".hex() + "0900" + b":synthLAB".hex())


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

        r, res = compile_r(TYPE + 'resource rDiskNames (1) {\n\t{ ":Install",":SystemTools1",'
                           '":SystemTools2",":Fonts",":synthLAB"; };\n};\n'
                           'resource rDiskNames (2) {\n\t{ ""; };\n};\n')
        if r.returncode:
            fails.append("rDiskNames did not compile: " + (r.stdout + r.stderr).strip()[-200:])
        got = res.get((2, 1))
        if got != APPLE:
            fails.append("rDiskNames 1 should be Apple's %d bytes %s, got %s"
                         % (len(APPLE), APPLE.hex(" "), got.hex(" ") if got else None))
        got = res.get((2, 2))
        if got != bytes.fromhex("0100 0000"):
            fails.append("an empty wstring should be 00 00 (after the count 01 00), got %s"
                         % (got.hex(" ") if got else None))
        r, _ = compile_r("type 0x0003 { wstring[4]; };\nresource 0x0003 (1) { \"ab\" };\n")
        if r.returncode == 0 or "wstring" not in (r.stdout + r.stderr):
            fails.append("wstring[n] should stay refused, naming wstring: rc=%d %s"
                         % (r.returncode, (r.stdout + r.stderr).strip()[-200:]))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: wstring is a word-length-prefixed string, as Apple's rDiskNames")
    return 0


if __name__ == "__main__":
    sys.exit(main())
