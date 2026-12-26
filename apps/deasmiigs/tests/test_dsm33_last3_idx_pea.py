#!/usr/bin/env python3
"""SANE ELEMSTAB+1 IDX, WindMgr getCoords (abs,X) INTERSEG, tl_mount PEA bankword.

DSM-33 last-3 non-SUPER residuals after seedfill (2026-09-06):

1. SANE_elems seg2+$00A9 R2 IDX:lda -- `lda |ELEMSTAB+1,Y` was `lda !$00B2,Y`.
2. WindMgr_WCtlDef seg4+$0046 I2 IDX:dispatch -- `jsr (getCoords,X)` was
   `jsr ($0030,X)`; asmiigs also needed nested-paren SEGREF parsing.
3. tl_mount seg1+$0303 R2/-16 -- `pea ^OKRect` was `DB $F4,$6B` / mid-label /
   `DB $04` after PEA lost instr_start.

Fail-before: each site missing after round-trip. Pass-after: all three kept.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

RELOC_RE = re.compile(
    r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
)
INTER_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
    r"\s+seg=(\d+)\s+segoff=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r"^  segment (\d+) ")


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=300, errors="replace"
    )


def has_creloc(dumpiigs, path, seg, off, shift):
    cur = -1
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = int(m.group(1))
            continue
        m = RELOC_RE.search(line)
        if not m:
            continue
        if cur == seg and int(m.group(1)) == 2 and int(m.group(2)) == shift:
            if int(m.group(3), 16) == off:
                return True
    return False


def has_cinterseg(dumpiigs, path, seg, off, shift=0):
    cur = -1
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = int(m.group(1))
            continue
        m = INTER_RE.search(line)
        if not m:
            continue
        if cur == seg and int(m.group(1)) == 2 and int(m.group(2)) == shift:
            if int(m.group(3), 16) == off:
                return True
    return False


def assemble(asmiigs, path, omf, inc):
    return run([asmiigs, path, "-o", omf] + inc)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    scripts = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"
    )
    sys.path.insert(0, scripts)
    import corpus_location

    src_root = corpus_location.find_corpus()
    orca = corpus_location.find_orca()
    if not src_root or not orca:
        print("SKIP: " + corpus_location.missing_message())
        return 0

    GT = os.path.join(src_root, "GSToolbox")
    sane = os.path.join(GT, "SANE", "elems.asm")
    wind = os.path.join(GT, "WindMgr", "WCtlDef.asm")
    tl = os.path.join(GT, "tl", "mount.asm")
    for p, label in ((sane, "elems.asm"), (wind, "WCtlDef.asm"), (tl, "mount.asm")):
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

    fails = []
    with tempfile.TemporaryDirectory() as td:
        # --- SANE ELEMSTAB+1 ---
        omf = os.path.join(td, "sane.omf")
        back_s = os.path.join(td, "sane.s")
        back = os.path.join(td, "sane.back.omf")
        r = assemble(args.asmiigs, sane, omf, inc + ["-I", os.path.dirname(sane)])
        if r.returncode:
            print("FAIL: assemble SANE\n" + (r.stderr or r.stdout)[-800:])
            return 1
        if not has_creloc(args.dumpiigs, omf, 2, 0xA9, 0):
            print("FAIL: original SANE missing R2 at seg2+$00A9")
            return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs SANE refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if re.search(r"lda\s+!\$00B2,Y", text, re.I):
            fails.append("SANE still emits lda !$00B2,Y literal")
        if not re.search(r"lda\s+!\w+\+\$0001,Y", text, re.I):
            fails.append("SANE missing lda !anchor+$0001,Y")
        r = assemble(args.asmiigs, back_s, back, inc)
        if r.returncode:
            fails.append("SANE reassembly failed")
        elif not has_creloc(args.dumpiigs, back, 2, 0xA9, 0):
            fails.append("SANE lost R2 at seg2+$00A9 after round-trip")

        # --- WindMgr getCoords (abs,X) ---
        omf = os.path.join(td, "wind.omf")
        back_s = os.path.join(td, "wind.s")
        back = os.path.join(td, "wind.back.omf")
        r = assemble(args.asmiigs, wind, omf, inc + ["-I", os.path.dirname(wind)])
        if r.returncode:
            print("FAIL: assemble WindMgr\n" + (r.stderr or r.stdout)[-800:])
            return 1
        if not has_cinterseg(args.dumpiigs, omf, 4, 0x46, 0):
            print("FAIL: original WindMgr missing I2 at seg4+$0046")
            return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs WindMgr refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if re.search(r"jsr\s+\(\$0030,X\)", text, re.I):
            fails.append("WindMgr still emits jsr ($0030,X) literal")
        if not re.search(r"jsr\s+\(&SEGREF\([^)]+\),X\)", text, re.I):
            fails.append("WindMgr missing jsr (&SEGREF(...),X)")
        r = assemble(args.asmiigs, back_s, back, inc)
        if r.returncode:
            fails.append("WindMgr reassembly failed: " + (r.stderr or "")[-200:])
        elif not has_cinterseg(args.dumpiigs, back, 4, 0x46, 0):
            fails.append("WindMgr lost I2 at seg4+$0046 after round-trip")

        # --- tl_mount PEA bankword ---
        omf = os.path.join(td, "tl.omf")
        back_s = os.path.join(td, "tl.s")
        back = os.path.join(td, "tl.back.omf")
        r = assemble(args.asmiigs, tl, omf, inc + ["-I", os.path.dirname(tl)])
        if r.returncode:
            print("FAIL: assemble tl_mount\n" + (r.stderr or r.stdout)[-800:])
            return 1
        if not has_creloc(args.dumpiigs, omf, 1, 0x303, -16):
            print("FAIL: original tl_mount missing R2/-16 at seg1+$0303")
            return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs tl_mount refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if re.search(r"DB\s+\$F4,\$6B\b", text, re.I):
            fails.append("tl_mount still emits DB $F4,$6B PEA split")
        if not re.search(r"pea\s+\^\w+", text, re.I):
            fails.append("tl_mount missing pea ^Label bankword")
        r = assemble(args.asmiigs, back_s, back, inc)
        if r.returncode:
            fails.append("tl_mount reassembly failed")
        elif not has_creloc(args.dumpiigs, back, 1, 0x303, -16):
            fails.append("tl_mount lost R2/-16 at seg1+$0303 after round-trip")

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: SANE ELEMSTAB+1 + WindMgr (abs,X) SEGREF + tl_mount pea^ keep records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
