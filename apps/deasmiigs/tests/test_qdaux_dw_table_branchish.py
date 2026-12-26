#!/usr/bin/env python3
"""QDAux GetSysIcon fileIcons DW-table branchish words. DSM-33.

fileIcons320/640 size=2 cRELOC DW tables include stackIcon=$0950 /
srcIcon=$0AF0 (bytes 50 09 / F0 0A = BVC/BEQ). force_imm16 must not treat
the prior DW high byte $09 as ORA #.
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

# QDAux GetSysIcon (seg 10) branchish DW sites from classify-after-i2tooltable
SITES = {(10, 0x131), (10, 0x133), (10, 0x143), (10, 0x145)}


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=300, errors="replace"
    )


def r2_at(dumpiigs, path, want):
    out, cur = set(), -1
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = int(m.group(1))
            continue
        m = RELOC_RE.search(line)
        if m and int(m.group(1)) == 2 and int(m.group(2)) == 0:
            key = (cur, int(m.group(3), 16))
            if key in want:
                out.add(key)
    return out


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

    path = os.path.join(src_root, "GSToolbox", "QDAux", "qdaux.asm")
    if not os.path.isfile(path):
        print("FAIL: qdaux.asm not found")
        return 1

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
        os.path.dirname(path),
    ]:
        if os.path.isdir(d):
            inc += ["-I", d]

    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "q.omf")
        back_s = os.path.join(td, "back.s")
        back = os.path.join(td, "back.omf")
        r = run([args.asmiigs, path, "-o", omf] + inc)
        if r.returncode:
            print("FAIL: assemble qdaux\n" + (r.stderr or r.stdout)[-800:])
            return 1
        orig = r2_at(args.dumpiigs, omf, SITES)
        if orig != SITES:
            print("FAIL: original missing fileIcons R2 sites: %r" % sorted(SITES - orig))
            return 1
        r = run([args.deasmiigs, omf, "--clean", "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="utf-8", errors="replace").read()
        # Fail-before symptom was bvc *+11 / beq data_0007DD inside the icon DW run.
        if re.search(r"bvc\s+\*\+11", text, re.I) and re.search(r"beq\s+data_", text, re.I):
            print("FAIL: classic fileIcons bvc/beq misdecode still present")
            return 1
        r = run([args.asmiigs, back_s, "-o", back])
        if r.returncode:
            print("FAIL: reassembly\n" + (r.stderr or r.stdout)[-800:])
            return 1
        got = r2_at(args.dumpiigs, back, SITES)
        lost = SITES - got
        if lost:
            print("FAIL: fileIcons R2 sites lost: %r" % sorted(lost))
            return 1
        print("PASS: QDAux fileIcons DW branchish R2 retained (%d)" % len(SITES))
        return 0


if __name__ == "__main__":
    sys.exit(main())
