#!/usr/bin/env python3
"""SANE / MISC.TOOLS SUPER R2 address-table DW via dsm51_reloc_field.

DSM-33 SUPER residual (2026-09-06): the address-table emitter fell back to
`DW $absnum` or bare `dw_seg_local` orphan EQU names.  Both assemble absolute
and drop SUPER/cRELOC.

Fail-before:
  SANE:   DW $025B / $02D2 / $0373 / $037A / $0383
  MISC:   data_0012D6 EQU $0119 ; DW data_0012D6
Pass-after:
  SANE:   Label-1 or landable/anchor+$delta with R2 retained
  MISC:   DW data_0012D5+$0001 / +$0002 with R2 retained

Corrected with DSM-95 (2026-10-28): the MISC check demanded the anchor+delta
SPELLING, which is one correct form, not the property.  Once IntSrc's RTS
dispatch is decoded its table targets -- three `rts` stubs -- are labels the
source defines, and `DW data_0012D6` names one; the R2 check is unchanged.
ASM-86 (2026-11-05) moved those stubs 2 bytes earlier (`data_0012D3..D5`);
the check now finds the three consecutive-address DWs instead of pinning names.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(
    0,
    os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"
    ),
)
import omf_sites  # noqa: E402


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=300, errors="replace"
    )


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    import corpus_location

    src_root = corpus_location.find_corpus()
    orca = corpus_location.find_orca()
    if not src_root or not orca:
        print("SKIP: " + corpus_location.missing_message())
        return 0

    GT = os.path.join(src_root, "GSToolbox")
    sane = os.path.join(GT, "SANE", "sane.asm")
    misc = os.path.join(GT, "MISC.TOOLS", "misc.tools.asm")
    for p, label in ((sane, "sane.asm"), (misc, "misc.tools.asm")):
        if not os.path.isfile(p):
            print("FAIL: %s not found at %s" % (label, p))
            return 1

    inc = []
    for d in [
        os.path.join(orca, "AInclude"),
        os.path.join(orca, "AppleUtil"),
        os.path.join(orca, "m2defs"),
        os.path.join(src_root, "GS.OS", "Common"),
        os.path.join(src_root, "A.U.G", "Finder"),
        os.path.join(src_root, "GS.OS", "NetBoot", "Console"),
        os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
        src_root,
        GT,
    ]:
        if os.path.isdir(d):
            inc += ["-I", d]

    # SANE seg7 SUPER R2 absnum sites (pre-fix)
    sane_offs = (0xEB, 0xEF, 0xF7, 0xF9, 0xFB)
    # MISC.TOOLS seg45 SUPER R2 orphan-EQU DW sites
    misc_offs = (0x33, 0x35)

    fails = []
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "sane.omf")
        back_s = os.path.join(td, "sane.s")
        back = os.path.join(td, "sane.back.omf")
        r = run([args.asmiigs, sane, "-o", omf] + inc + ["-I", os.path.dirname(sane)])
        if r.returncode:
            print("FAIL: assemble sane\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        for off in sane_offs:
            site = a.get((7, off))
            if not site or site[0] != "R" or site[1] != 2 or not site[3]:
                print("FAIL: original SANE missing SUPER R2 at seg7+$%04X" % off)
                return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs sane refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        for absn in ("$025B", "$02D2", "$0373", "$037A", "$0383"):
            if re.search(r"\bDW\s+" + re.escape(absn) + r"\b", text, re.I):
                fails.append("SANE still emits DW %s (absnum)" % absn)
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode:
            fails.append("SANE reassembly failed")
        else:
            b = omf_sites.reloc_sites(args.dumpiigs, back)
            for off in sane_offs:
                if (7, off) not in b:
                    fails.append(
                        "SANE lost R2 at seg7+$%04X after round-trip" % off
                    )

        omf = os.path.join(td, "misc.omf")
        back_s = os.path.join(td, "misc.s")
        back = os.path.join(td, "misc.back.omf")
        r = run(
            [args.asmiigs, misc, "-o", omf] + inc + ["-I", os.path.dirname(misc)]
        )
        if r.returncode:
            print("FAIL: assemble misc.tools\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        for off in misc_offs:
            site = a.get((45, off))
            if not site or site[0] != "R" or site[1] != 2 or not site[3]:
                print(
                    "FAIL: original MISC missing SUPER R2 at seg45+$%04X" % off
                )
                return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs misc refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if re.search(r"^data_0012D6\s+EQU\s+", text, re.I | re.M):
            if re.search(r"\bDW\s+data_0012D6\b", text, re.I):
                fails.append("MISC still emits DW data_0012D6 (orphan EQU)")
        # Either correct spelling: an anchor plus the delta, or -- once the
        # entry's target is a label the source defines (DSM-95, which
        # decodes IntSrc's dispatch and labels its `rts` stubs) -- that label.
        # The stub labels are named by address, and the address moves with any
        # width change upstream (ASM-86 moved them 2 bytes earlier), so find
        # the table as three DWs naming consecutive addresses (base, +1, +2)
        # rather than pinning the names.
        dws = [int(h, 16) for h in
               re.findall(r"^\s+DW\s+data_([0-9A-F]{6})\s*$", text, re.I | re.M)]
        base = next((x for i, x in enumerate(dws[:-2])
                     if dws[i + 1] == x + 1 and dws[i + 2] == x + 2), None)
        for delta in (1, 2):
            name = "data_%06X" % (base + delta) if base is not None else None
            anchored = re.search(r"\bDW\s+\w+\+\$%04X\b" % delta, text, re.I)
            labelled = name and (re.search(r"\bDW\s+%s\b" % name, text, re.I) and
                                 re.search(r"^%s\s*$" % name, text, re.I | re.M))
            if not (anchored or labelled):
                fails.append("MISC entry +%d is neither anchor+$%04X nor a "
                             "defined label" % (delta, delta))
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode:
            fails.append("MISC reassembly failed")
        else:
            b = omf_sites.reloc_sites(args.dumpiigs, back)
            for off in misc_offs:
                if (45, off) not in b:
                    fails.append(
                        "MISC lost R2 at seg45+$%04X after round-trip" % off
                    )

    if fails:
        print("FAIL:")
        for f in fails:
            print("  -", f)
        return 1
    print(
        "PASS: SANE absnum + MISC orphan-EQU address-table DW recover SUPER R2"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
