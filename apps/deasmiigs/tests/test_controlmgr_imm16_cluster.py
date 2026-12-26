#!/usr/bin/env python3
"""ControlMgr set_patt IMM16 M/X cluster recovery. DSM-33.

set_patt opens with and #$FF00 / ldy #clrWhite / ldx #bank under native
16-bit M/X but no local REP. Emit walk at 8-bit cascades to tsb/clc and
drops three size=2 cINTERSEG sites. Clustered size=2 after imm-mx forces
LONGA/LONGI ON.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys

INTER_RE = re.compile(
    r"cINTERSEG\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r"^  segment (\d+) ")

# ControlMgr set_patt (seg 82) residual I2 sites from classify-after-i2tooltable
SITES = {(82, 0x12), (82, 0x17), (82, 0x1A)}


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=300, errors="replace"
    )


def i2_at(dumpiigs, path, want):
    out, cur = set(), -1
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = int(m.group(1))
            continue
        m = INTER_RE.search(line)
        if m and int(m.group(1)) == 2:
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

    path = os.path.join(src_root, "GSToolbox", "ControlMgr", "ControlMgr.asm")
    if not os.path.isfile(path):
        print("FAIL: ControlMgr.asm not found")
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

    import tempfile

    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "cm.omf")
        back_s = os.path.join(td, "back.s")
        back = os.path.join(td, "back.omf")
        r = run([args.asmiigs, path, "-o", omf] + inc)
        if r.returncode:
            print("FAIL: assemble ControlMgr\n" + (r.stderr or r.stdout)[-800:])
            return 1
        orig = i2_at(args.dumpiigs, omf, SITES)
        if orig != SITES:
            print("FAIL: original missing set_patt I2 sites: %r" % sorted(SITES - orig))
            return 1
        r = run([args.deasmiigs, omf, "--clean", "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="utf-8", errors="replace").read()
        if not re.search(r"and\s+#\$FF00", text, re.I):
            print("FAIL: recovered source missing and #$FF00 (still 8-bit cascade?)")
            # show set_patt vicinity
            lines = text.splitlines()
            for i, l in enumerate(lines):
                if re.match(r"set_patt\s", l):
                    for j in range(i, min(i + 20, len(lines))):
                        print(" ", lines[j][:120])
                    break
            return 1
        r = run([args.asmiigs, back_s, "-o", back])
        if r.returncode:
            print("FAIL: reassembly\n" + (r.stderr or r.stdout)[-800:])
            return 1
        got = i2_at(args.dumpiigs, back, SITES)
        lost = SITES - got
        if lost:
            print("FAIL: set_patt I2 INTERSEGs lost: %r" % sorted(lost))
            return 1
        print("PASS: ControlMgr set_patt IMM16 cluster I2 retained (%d)" % len(SITES))
        return 0


if __name__ == "__main__":
    sys.exit(main())
