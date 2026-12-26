#!/usr/bin/env python3
"""QDAux seedfill / MediaCtl UniqueFile SUPER R2 IDX orphan-EQU reorder.

DSM-33 SUPER residual (2026-09-06): ABS,X/Y accepted orphan EQU names for
mid-instruction SMC targets before dsm33_spell_anchor_delta.  Plain ABS already
spelled landable anchor+$delta first.  Orphan EQU is absolute to asmiigs, so
SUPER/cRELOC was dropped.

Fail-before (seedfill):
  lookup_add_2_L5 EQU $0AC7
  sta lookup_add_2_L5,X
Pass-after:
  sta lookup_add_2_L4+$0002,X  (and peers) with R2 retained at SUPER sites.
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
    seed = os.path.join(GT, "QDAux", "seedfill.asm")
    media = os.path.join(GT, "MediaCtlTool", "MediaCtrlMgr.asm")
    for p, label in ((seed, "seedfill.asm"), (media, "MediaCtrlMgr.asm")):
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

    # seedfill SUPER R2 sites that were orphan-EQU before the reorder
    seed_offs = (0x175, 0x17B, 0x187, 0x18D, 0x193, 0x199, 0x19F)
    media_offs = (0x25, 0x37)

    fails = []
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "sf.omf")
        back_s = os.path.join(td, "sf.s")
        back = os.path.join(td, "sf.back.omf")
        r = run([args.asmiigs, seed, "-o", omf] + inc + ["-I", os.path.dirname(seed)])
        if r.returncode:
            print("FAIL: assemble seedfill\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        for off in seed_offs:
            site = a.get((1, off))
            if not site or site[0] != "R" or site[1] != 2:
                print("FAIL: original seedfill missing R2 at seg1+$%04X" % off)
                return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs seedfill refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if re.search(r"sta\s+lookup_add_2_L5,X", text, re.I):
            fails.append("seedfill still emits sta lookup_add_2_L5,X (orphan EQU)")
        # The guarded defect is an ABS,X store spelled through an orphan EQU
        # (absolute to asmiigs, so its relocation is dropped).  Before ASM-85
        # the truncated `movelong` expansions put these targets mid-instruction,
        # so the fix showed up as `anchor+$0002,X`; with the full expansions
        # they are instruction starts and get plain labels.  Check the
        # property itself: no `sta NAME,X` names an EQU.
        equs = {m.group(1).lower() for m in re.finditer(r"^(\w+)\s+EQU\b", text, re.I | re.M)}
        bad = sorted({m.group(1) for m in re.finditer(r"\bsta\s+!?(\w+),X", text, re.I)
                      if m.group(1).lower() in equs})
        if bad:
            fails.append("seedfill sta ...,X through orphan EQU: %s" % ", ".join(bad[:5]))
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode:
            fails.append("seedfill reassembly failed")
        else:
            b = omf_sites.reloc_sites(args.dumpiigs, back)
            for off in seed_offs:
                if (1, off) not in b:
                    fails.append("seedfill lost R2 at seg1+$%04X after round-trip" % off)

        omf = os.path.join(td, "mm.omf")
        back_s = os.path.join(td, "mm.s")
        back = os.path.join(td, "mm.back.omf")
        r = run(
            [args.asmiigs, media, "-o", omf] + inc + ["-I", os.path.dirname(media)]
        )
        if r.returncode:
            print("FAIL: assemble MediaCtrlMgr\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        for off in media_offs:
            site = a.get((16, off))
            if not site or site[0] != "R" or site[1] != 2:
                print("FAIL: original MediaCtrl missing R2 at seg16+$%04X" % off)
                return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs MediaCtrl refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        # Prefer anchor+$delta,Y over bare orphan EQU use
        if re.search(r"sta\s+!?loc_00050E,Y", text, re.I) and not re.search(
            r"sta\s+!?\w+\+\$[0-9A-Fa-f]+,Y", text, re.I
        ):
            # only fail if the orphan EQU form is present without any +delta,Y
            if "loc_00050E   EQU" in text or "loc_00050E EQU" in text:
                fails.append("MediaCtrl still uses orphan EQU loc_00050E in sta ,Y")
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode:
            fails.append("MediaCtrl reassembly failed")
        else:
            b = omf_sites.reloc_sites(args.dumpiigs, back)
            for off in media_offs:
                if (16, off) not in b:
                    fails.append(
                        "MediaCtrl lost R2 at seg16+$%04X after round-trip" % off
                    )

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: seedfill + MediaCtrl SUPER R2 IDX orphan-EQU keep records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
