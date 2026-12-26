#!/usr/bin/env python3
"""IW CompleteWrite>>16 bankword + MM TableAddress DW. DSM-33.

IW BackGround `pea CompleteWrite>>16` (seg7+$005F, shift=-16) historically
emitted `pea !$00AC` when the target was unnamed to format_operand.
MMLoader `sta TableAddress` (seg1+$00BF) demoted to `DW data_000106` EQU
and dropped the size=2 cRELOC.

Fail-before: missing shift=-16 at IW/seedfill sites and/or missing shift=0 at MM site
after round-trip. Pass-after: all three records survive.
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
SEG_RE = re.compile(r"^  segment (\d+) ")

# (module_key, seg, off, shift)
IW_SITE = (7, 0x5F, -16)   # pea CompleteWrite>>16
MM_SITE = (1, 0xCB, 0)     # sta TableAddress operand (+$C since ASM-85)
SF_SITE = (1, 0x1CF, -16)  # seedfill ldx #^…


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
    iw = os.path.join(GT, "PrinterDrivers", "IW", "IW.ASM")
    if not os.path.isfile(iw):
        iw = os.path.join(GT, "PrinterDrivers", "IW", "iw.asm")
    mm = os.path.join(GT, "MM", "mm.loader.asm")
    sf = os.path.join(GT, "QDAux", "seedfill.asm")
    for p, label in ((iw, "IW.ASM"), (mm, "mm.loader.asm"), (sf, "seedfill.asm")):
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
        # --- IW bankword pea ---
        omf = os.path.join(td, "iw.omf")
        back_s = os.path.join(td, "iw.s")
        back = os.path.join(td, "iw.back.omf")
        r = assemble(args.asmiigs, iw, omf, inc + corpus_location.makefile_defines(iw) + ["-I", os.path.dirname(iw)])
        if r.returncode:
            print("FAIL: assemble IW\n" + (r.stderr or r.stdout)[-800:])
            return 1
        if not has_creloc(args.dumpiigs, omf, *IW_SITE):
            print("FAIL: original IW missing shift=-16 at seg7+$005F")
            return 1
        r = run([args.deasmiigs, omf, "--clean", "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs IW refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if re.search(r"pea\s+!?\$00AC\b", text, re.I):
            fails.append("IW still emits pea !$00AC literal")
        r = assemble(args.asmiigs, back_s, back, inc)
        if r.returncode:
            fails.append("IW reassembly failed")
        elif not has_creloc(args.dumpiigs, back, *IW_SITE):
            fails.append("IW lost shift=-16 cRELOC at seg7+$005F after round-trip")

        # --- MM DW / sta TableAddress ---
        omf = os.path.join(td, "mm.omf")
        back_s = os.path.join(td, "mm.s")
        back = os.path.join(td, "mm.back.omf")
        r = assemble(args.asmiigs, mm, omf, inc + ["-I", os.path.dirname(mm)])
        if r.returncode:
            print("FAIL: assemble MM\n" + (r.stderr or r.stdout)[-800:])
            return 1
        if not has_creloc(args.dumpiigs, omf, *MM_SITE):
            print("FAIL: original MM missing size=2 at seg1+$00BF")
            return 1
        r = run([args.deasmiigs, omf, "--clean", "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs MM refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        r = assemble(args.asmiigs, back_s, back, inc)
        if r.returncode:
            fails.append("MM reassembly failed")
        elif not has_creloc(args.dumpiigs, back, *MM_SITE):
            fails.append("MM lost size=2 cRELOC at seg1+$00BF after round-trip")

        # --- QDAux seedfill IMM bankword (adjacent easy win) ---
        omf = os.path.join(td, "sf.omf")
        back_s = os.path.join(td, "sf.s")
        back = os.path.join(td, "sf.back.omf")
        r = assemble(args.asmiigs, sf, omf, inc + ["-I", os.path.dirname(sf)])
        if r.returncode:
            print("FAIL: assemble seedfill\n" + (r.stderr or r.stdout)[-800:])
            return 1
        if not has_creloc(args.dumpiigs, omf, *SF_SITE):
            print("FAIL: original seedfill missing shift=-16 at seg1+$01CF")
            return 1
        r = run([args.deasmiigs, omf, "--clean", "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs seedfill refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if not re.search(r"ldx\s+#\^\w+", text, re.I):
            fails.append("seedfill still emits ldx #$imm instead of #^Label")
        r = assemble(args.asmiigs, back_s, back, inc)
        if r.returncode:
            fails.append("seedfill reassembly failed")
        elif not has_creloc(args.dumpiigs, back, *SF_SITE):
            fails.append("seedfill lost shift=-16 cRELOC at seg1+$01CF after round-trip")

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: IW bankword pea + MM DW_labelish + seedfill #^ keep cRELOC")
    return 0


if __name__ == "__main__":
    sys.exit(main())
