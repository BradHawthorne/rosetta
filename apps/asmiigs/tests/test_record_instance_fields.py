#!/usr/bin/env python3
"""A field of a record instance is an address in its segment. Ledger ASM-69.

`POpen ds openParms` (GS.OS Loader, Data.a) reserves an instance of a record
template, and `POpen.refNum` names a field inside it: the address of POpen
plus the field's offset. asmiigs defined each `label.field` once, in pass 1,
as an absolute exported equate:

- no relocation record, so `lda |POpen.fileType` read a bank-0 segment offset
  wherever the segment loaded;
- the pass-1 address, frozen, so any instruction before it that shrank in
  pass 2 (a forward reference resolving to direct page) left every field
  several bytes past the storage it names -- in the Loader, $50 to $74 bytes;
- a GEQU export of every field, which no module asked for.

The fixture puts a forward-referenced direct-page operand ahead of the
instance, links, loads the image two bytes below a bank boundary in the
simulator and reads each field reference back against `dc.l POpen`, a plain
label reference that was always relocated correctly.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

MAIN = """         MACHINE M65816
         LONGA ON
         LONGI ON
openParms record 0
pCount   ds.w  1
refNum   ds.w  1
fileType ds.w  1
         endr
MAIN     PROC
         stp
         lda   Fwd
F1       lda   |POpen.fileType
F2       dc.l  POpen.refNum
F3       pea   ^POpen.fileType
F4       dc.w  POpen.pCount
TP       dc.l  POpen
Globals  Record
Pad      dc.w  0
POpen    ds    openParms
Tail     dc.w  0
         EndR
         ENDP
Fwd      equ   $12
         END
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def rows(listing):
    out = {}
    for line in open(listing, encoding="latin-1"):
        m = re.match(r"^\s*\d+\s+([0-9A-F]{6})\s+(?:[0-9A-F]{2}\s)*\s*(\w+)\s", line)
        if m and m.group(2) in ("F1", "F2", "F3", "F4", "TP", "POpen"):
            out[m.group(2)] = int(m.group(1), 16)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "main.s")
        obj = os.path.join(td, "main.o")
        lst = os.path.join(td, "main.lst")
        image = os.path.join(td, "prog")
        with open(src, "w", newline="\n") as fh:
            fh.write(MAIN)
        r = run([args.asmiigs, src, "-o", obj, "-l", lst])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        dump = run([args.dumpiigs, obj]).stdout
        exported = re.findall(r"\$E[67] G\w+\s+sym=(POpen\.\w+)", dump)
        if exported:
            fails.append("record instance fields exported: %s" % sorted(set(exported)))
        r = run([args.linkiigs, obj, "-o", image])
        if r.returncode != 0:
            print("FAIL: link failed\n" + r.stdout + r.stderr)
            return 1

        off = rows(lst)
        missing = [n for n in ("F1", "F2", "F3", "F4", "TP", "POpen") if n not in off]
        if missing:
            print("FAIL: listing rows not found for %s" % missing)
            return 1

        # POpen two bytes below a bank boundary: refNum and fileType are in
        # the next bank, so a lost bank or a frozen offset both show.
        load = 0x30000 - 2 - off["POpen"]
        probe = run([args.sim, image, "%X" % load,
                     "%X:16=0" % (load + off["TP"]), "%X:16=0" % (load + off["TP"] + 2)])
        got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                         probe.stdout + probe.stderr)
        if len(got) != 2:
            print("FAIL: could not read `dc.l POpen` back\n" + probe.stdout + probe.stderr)
            return 1
        P = int(got[0][1], 16) | (int(got[1][1], 16) << 16)
        if P != load + off["POpen"]:
            fails.append("`dc.l POpen` read back $%06X, POpen is at $%06X"
                         % (P, load + off["POpen"]))

        w16 = 0xFFFF
        checks = [  # (row, operand offset, width, value, source)
            ("F1", 1, 16, (P + 4) & w16, "lda |POpen.fileType"),
            ("F2", 0, 16, (P + 2) & w16, "dc.l POpen.refNum (low word)"),
            ("F2", 2, 16, (P + 2) >> 16, "dc.l POpen.refNum (high word)"),
            ("F3", 1, 16, (P + 4) >> 16, "pea ^POpen.fileType"),
            ("F4", 0, 16, P & w16, "dc.w POpen.pCount"),
        ]
        argv = [args.sim, image, "%X" % load]
        for name, d, width, val, _ in checks:
            argv.append("%X:%d=%X" % (load + off[name] + d, width, val))
        r = run(argv)
        out = r.stdout + r.stderr
        res = re.findall(r"\[(PASS|FAIL)\] \$([0-9A-F]+):(\d+)\s+expect \$([0-9A-F]+)\s+got \$([0-9A-F]+)", out)
        if len(res) != len(checks):
            fails.append("the simulator reported %d of %d checks\n%s" % (len(res), len(checks), out))
        else:
            for (verdict, _a, _w, want, have), (_n, _d, _wd, _v, text) in zip(res, checks):
                if verdict != "PASS":
                    fails.append("`%s` loaded with POpen at $%06X reads $%s, want $%s"
                                 % (text, P, have, want))

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: record instance fields relocate at their final address and stay private")
    return 0


if __name__ == "__main__":
    sys.exit(main())
