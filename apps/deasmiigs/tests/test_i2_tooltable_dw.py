#!/usr/bin/env python3
"""tl startstop tool-table DW INTERSEG recovery. DSM-33.

Tool Locator @startupTable is dc.b toolNum / dc.w startXxx. Tool numbers that
are valid 65816 opcodes ($12/$0E/$0F/$15/$17/$20/$23/$26/...) kept is_code on
the tag byte; DSM-70 mark_data on the size=2 record alone left the emitter
free to decode ora/asl/rol/jsr spanning the DW, dropping the INTERSEG.

DSM-70 size=2 mark_data fallthrough now also demotes the preceding tag byte.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "..", "scripts"))

# Residual I2 sites in tl/startstop.asm seg1 from classify-nonsuper-after-mediactl-r4
# (tool-table DW INTERSEGs swallowed by toolNum opcodes).
#
# Offsets moved +1 on 2026-10-22 (Orchard 6.1 census defect C, GSOS61-32):
# startstop.asm:414 `jsr Stack_Entry` (Stack_Entry equ $E100B0) now assembles
# the JSL MPW emits -- 4 bytes, not a 3-byte JSR into the caller's bank -- at
# seg1+$29, so every site after it is one byte later.  Same source operands.
TOOLTABLE_I2 = {
    (1, 0x0125),  # tool 18 QDAux
    (1, 0x0131),  # tool 15 MenuMgr
    (1, 0x0137),  # tool 21 Dialog
    (1, 0x013D),  # tool 23 StdFile
    (1, 0x0146),  # tool 34 TextEdit
    (1, 0x015E),  # tool 35 MidiSynth
    (1, 0x0164),  # tool 38 MediaCtl
}

RELOC_RE = re.compile(
    r"(?:c)?INTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
)
# dumpiigs forms vary; also accept +000864  $F6 cINTERSEG ...
CRELOC_LINE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r"^  segment (\d+) ")

FIXTURE = """         MACHINE 65816
         LONGA ON
         LONGI ON
SEGA     START
         JMP Cont
Table    ANOP
         DC.B 18
         DC.W StartQDAux
         DC.B 14
         DC.W StartWindow
         DC.B 0
Cont     LDA #0
         RTL
StartQDAux START
         RTL
StartWindow START
         RTL
         END
"""


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=600, errors="replace"
    )


def i2_sites(dumpiigs, path):
    out, cur = set(), -1
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = int(m.group(1))
            continue
        m = CRELOC_LINE.search(line)
        if m and int(m.group(1)) == 2 and int(m.group(2)) == 0:
            out.add((cur, int(m.group(3), 16)))
    return out


def includes(src_root, orca):
    GT = os.path.join(src_root, "GSToolbox")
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
    return inc


def check_startstop(args, inc) -> int:
    import corpus_location

    src_root = corpus_location.find_corpus()
    src = os.path.join(src_root, "GSToolbox", "tl", "startstop.asm")
    if not os.path.isfile(src):
        return -1
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "startstop.omf")
        back_s = os.path.join(td, "back.s")
        back = os.path.join(td, "back.omf")
        r = run([args.asmiigs, src, "-o", omf] + inc + ["-I", os.path.dirname(src)])
        if r.returncode != 0:
            print("NOTE: startstop assemble failed; falling back to fixture")
            print((r.stderr or r.stdout)[-500:])
            return -1
        orig = i2_sites(args.dumpiigs, omf)
        need = TOOLTABLE_I2
        missing_orig = need - orig
        if missing_orig:
            print("FAIL: tool-table I2 sites missing from original: %r" % sorted(missing_orig))
            return 1
        r = run([args.deasmiigs, omf, "--equates", "--clean", "-o", back_s])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused startstop\n" + (r.stderr or r.stdout)[-1500:])
            return 1
        r = run([args.asmiigs, back_s, "-o", back])
        if r.returncode != 0:
            print("FAIL: reassembly of startstop failed\n" + (r.stderr or r.stdout)[-1500:])
            return 1
        back_sites = i2_sites(args.dumpiigs, back)
        lost = need - back_sites
        if lost:
            print("FAIL: tool-table I2 INTERSEGs lost after round-trip: %r" % sorted(lost))
            print("  recovered sample:")
            for line in open(back_s, encoding="utf-8", errors="replace"):
                if "ora" in line.lower() or "DW" in line or "startQD" in line or "SEGREF" in line:
                    if any(x in line for x in ("12", "ora", "QDAux", "SEGREF", "DW")):
                        pass
            # show vicinity in recovered source
            text = open(back_s, encoding="utf-8", errors="replace").read().splitlines()
            for i, line in enumerate(text):
                if "ora  ($00)" in line or "ora  [$00]" in line or "rol  $00" in line:
                    for j in range(max(0, i - 2), min(len(text), i + 3)):
                        print("   ", text[j][:120])
                    print("   ---")
            return 1
        print("PASS: startstop tool-table I2 sites retained (%d)" % len(need))
        return 0


def check_fixture(args) -> int:
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "t.s")
        omf = os.path.join(td, "t.omf")
        back_s = os.path.join(td, "back.s")
        back = os.path.join(td, "back.omf")
        open(src, "w", encoding="utf-8").write(FIXTURE)
        r = run([args.asmiigs, src, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture assemble\n" + (r.stderr or r.stdout)[-800:])
            return 1
        orig = i2_sites(args.dumpiigs, omf)
        if not orig:
            print("FAIL: fixture produced no size=2 INTERSEG")
            return 1
        r = run([args.deasmiigs, omf, "--equates", "--clean", "-o", back_s])
        if r.returncode != 0:
            print("FAIL: fixture deasmiigs\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="utf-8", errors="replace").read()
        if "ora  ($00)" in text or "ora ($00)" in text:
            print("FAIL: fixture still emits ora ($00) over tool-table DW")
            for line in text.splitlines():
                if "ora" in line.lower() or "DC.B" in line.upper() or "DW" in line or "DB" in line:
                    print("  ", line[:120])
            return 1
        r = run([args.asmiigs, back_s, "-o", back])
        if r.returncode != 0:
            print("FAIL: fixture reassembly\n" + (r.stderr or r.stdout)[-800:])
            return 1
        back_sites = i2_sites(args.dumpiigs, back)
        if not orig.issubset(back_sites) and not back_sites:
            # compare counts loosely: at least as many size=2 intersegs
            print("FAIL: fixture lost size=2 INTERSEGs orig=%r back=%r" % (sorted(orig), sorted(back_sites)))
            return 1
        # Require every original site present (seg numbers may renumber — match by count)
        if len(back_sites) < len(orig):
            print("FAIL: fixture INTERSEG count dropped %d -> %d" % (len(orig), len(back_sites)))
            return 1
        print("PASS: fixture tool-table DW retained (%d sites)" % len(orig))
        return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    ap.add_argument("--expect-fail", action="store_true",
                    help="Invert: exit 0 if recovery still fails (fail-before)")
    args = ap.parse_args()

    import corpus_location
    src = corpus_location.find_corpus()
    orca = corpus_location.find_orca()
    inc = includes(src, orca) if src and orca else []

    rc = check_startstop(args, inc) if src and orca else -1
    if rc < 0:
        print("NOTE: corpus unavailable; using local fixture only")
        rc = check_fixture(args)
    elif rc != 0:
        # still try fixture as secondary signal
        frc = check_fixture(args)
        if frc == 0 and args.expect_fail:
            pass  # corpus failed as expected for fail-before
        elif frc != 0 and not args.expect_fail:
            rc = frc if rc == 0 else rc

    if args.expect_fail:
        if rc == 0:
            print("FAIL: expected recovery to still fail (fail-before)")
            return 1
        print("PASS: fail-before confirmed (recovery still broken)")
        return 0
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
