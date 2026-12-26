#!/usr/bin/env python3
"""includes/Types.r matches the Resource Manager's type codes (ROS-4).

The bundled Types.r #defined rMenuBar $8002, rMenu $8003, rMenuItem $8004,
rCString $8007, rPicture $8008, rCursor $800C, rToolStartup $8010 and more --
not the Resource Manager's numbers (Toolbox Reference vol. 3; APW
TypesIIGS.r), which include/rez.h already had.  A menu bar compiled through it
was stored as type $8002, so NewMenuBar2 at run time died with "Could not
load/unload resource. Type=8008 ID=00000001 Error=1E06" (seen booting the
Christmas 2026 disk in GSSquared).  Its 'release' was also $80 ('final');
TypesIIGS.r's release is $A0.

Second defect, same boot: Types.r had none of TypesIIGS.r's reference-kind
constants, so the demo's rMenu guessed $0200 for "items are resources";
GS/OS 6.0.1's Menu Manager read that as no items at all (CountMItems 0) and
no menu key equivalent ever matched -- Open-Apple-Q did nothing.  Types.r now
defines refIs*, the menu/item ref shifts (itemRefShift $1000, measured in
GSSquared) and the menu/item flag names (values from the ORCA equates).

Checks: every type code Types.r defines equals rez.h's (or is a documented
alias), the keystone codes are Apple's, release/final are right, the
reference/flag constants have their values, and resources compiled with
#include "Types.r" land under $8008 / carry rMenu flags $A008 and rMenuItem
flags $8000 / $8040.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
INC = os.path.join(HERE, "..", "includes")
REZ_H = os.path.join(HERE, "..", "include", "rez.h")
ALIASES = {"rWindow": 0x800E, "rControl": 0x8004, "rControlColor": 0x800D, "rSound": 0x8024}
KEYSTONE = {"rIcon": 0x8001, "rPicture": 0x8002, "rControlList": 0x8003, "rControlTemplate": 0x8004,
            "rPString": 0x8006, "rStringList": 0x8007, "rMenuBar": 0x8008, "rMenu": 0x8009,
            "rMenuItem": 0x800A, "rToolStartup": 0x8013, "rAlertString": 0x8015, "rCString": 0x801D,
            "rCursor": 0x8027, "rVersion": 0x8029, "rComment": 0x802A, "rBundle": 0x802B}


def main() -> int:
    fails = []
    tr = open(os.path.join(INC, "Types.r"), encoding="latin-1").read()
    types = {m.group(1): int(m.group(2), 16) for m in re.finditer(r"#define\s+(r[A-Z]\w*)\s+\$([0-9A-Fa-f]{4})\b", tr)}
    rez = {m.group(1): int(m.group(2), 16) for m in re.finditer(r"#define\s+(r[A-Z]\w*)\s+0x([0-9A-Fa-f]+)", open(REZ_H).read())}
    for n, v in sorted(types.items()):
        want = rez.get(n, ALIASES.get(n))
        if want is None:
            fails.append("Types.r defines %s $%04X, which is neither in rez.h nor a known alias" % (n, v))
        elif v != want:
            fails.append("Types.r %s = $%04X, Resource Manager says $%04X" % (n, v, want))
    for n, v in KEYSTONE.items():
        if types.get(n) != v:
            fails.append("keystone %s should be $%04X (got %s)" % (n, v, types.get(n)))
    for n in rez:
        if n not in types and n != "rCustomScheme":
            fails.append("Types.r is missing %s" % n)
    consts = {m.group(1): int(m.group(2), 16) for m in re.finditer(r"#define\s+(\w+)\s+\$([0-9A-Fa-f]+)", tr)}
    for n, v in {"refIsPointer": 0, "refIsHandle": 1, "refIsResource": 2, "menuTitleRefShift": 0x4000,
                 "itemRefShift": 0x1000, "itemTitleRefShift": 0x4000, "itemStructRefShift": 0x0100,
                 "fAllowCache": 8, "fCustom": 0x10, "fXOR": 0x20, "fDisabled": 0x80, "fBold": 1,
                 "fItalic": 2, "fUnderline": 4, "fDivider": 0x40, "fItemStruct": 0x400,
                 "fOutline": 0x800, "fShadow": 0x1000}.items():
        if consts.get(n) != v:
            fails.append("Types.r %s should be $%04X (got %s)" % (n, v, consts.get(n)))
    rel = re.search(r"#define\s+release\s+\$([0-9A-Fa-f]+)", tr)
    fin = re.search(r"#define\s+final\s+\$([0-9A-Fa-f]+)", tr)
    if not rel or int(rel.group(1), 16) != 0xA0 or not fin or int(fin.group(1), 16) != 0x80:
        fails.append("release must be $A0 and final $80 (TypesIIGS.r)")

    rezbin = os.environ.get("REZIIGS_BIN")
    if rezbin and os.path.exists(rezbin):
        with tempfile.TemporaryDirectory() as td:
            src = os.path.join(td, "m.r")
            open(src, "w").write('#include "Types.r"\n'
                                 'type rMenuBar { integer = 0; hex integer = $8000; array { hex longint; }; hex longint = 0; };\n'
                                 'resource rMenuBar (1) { { 1, 2 } };\n')
            out = os.path.join(td, "m.res")
            p = subprocess.run([rezbin, "-I", INC, "-o", out, src], capture_output=True, text=True, timeout=60)
            if p.returncode != 0:
                fails.append("reziigs failed: " + p.stderr.strip()[:300])
            else:
                data = open(out, "rb").read()
                if b"\x08\x80\x01\x00\x00\x00" not in data:
                    fails.append("rMenuBar 1 is not in the resource map as type $8008")
                if b"\x02\x80\x01\x00\x00\x00" in data:
                    fails.append("rMenuBar 1 still lands as type $8002")
            src2 = os.path.join(td, "m2.r")
            open(src2, "w").write(
                '#include "Types.r"\n'
                'type rMenu { integer = 0; integer; hex integer; hex longint; array { hex longint; }; hex longint = 0; };\n'
                'type rMenuItem { integer = 0; integer; char; char; hex integer = 0; hex integer; hex longint; };\n'
                'resource rMenu (2) { 2, refIsResource * menuTitleRefShift + refIsResource * itemRefShift'
                ' + fAllowCache, 2, { 256 } };\n'
                'resource rMenuItem (256) { 256, "Q", "q", refIsResource * itemTitleRefShift, 256 };\n'
                'resource rMenuItem (299) { 299, "", "", refIsResource * itemTitleRefShift + fDivider, 299 };\n')
            out2 = os.path.join(td, "m2.res")
            p = subprocess.run([rezbin, "-I", INC, "-o", out2, src2], capture_output=True, text=True, timeout=60)
            d2 = open(out2, "rb").read() if p.returncode == 0 else b""
            if b"\x00\x00\x02\x00\x08\xA0\x02\x00\x00\x00\x00\x01\x00\x00" not in d2:
                fails.append("rMenu flags are not $A008 (items as resources): %s" % p.stderr.strip()[:200])
            if b"\x00\x00\x00\x01\x51\x71\x00\x00\x00\x80" not in d2:
                fails.append("rMenuItem 256 flags are not $8000")
            if b"\x00\x00\x2B\x01\x00\x00\x00\x00\x40\x80" not in d2:
                fails.append("divider rMenuItem flags are not $8040")
    else:
        print("note: REZIIGS_BIN not set; compiled-map check skipped (table checks ran)")
    for f in fails:
        print("FAIL  " + f)
    if fails:
        return 1
    print("PASS: Types.r type codes are the Resource Manager's (%d checked)" % len(types))
    return 0


if __name__ == "__main__":
    sys.exit(main())
