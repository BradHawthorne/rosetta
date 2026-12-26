#!/usr/bin/env python3
"""MediaCtl R4 DL OldPrefix/DriverPath through mid-MVN / NUL demotion. DSM-33.

Size=4 cRELOC targets (OldPrefix after false mvn from length $0054;
DriverPath after DirPath string decoded as code) lost is_code to NUL-run
demotion while the covering opcode stayed coded. DSM-91 skipped (!is_code[t]),
labels became orphan EQU, reassembly dropped the cRELOCs.

Primary gate: MediaCtrlMgr.asm round-trip (same includes as reloc_fidelity
probes). Local fixture covers the OldPrefix mid-MVN shape when corpus
assembly is unavailable.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "..", "scripts"))

MEDIA_R4 = {(12, 0x014E), (56, 0x0173)}

RELOC_RE = re.compile(
    r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r"^  segment (\d+) ")

# Minimal OldPrefix shape: length word $0054 then zero buffer labelled Tgt,
# with a DC.L Tgt so size=4 cRELOC must survive (false MVN + NUL demotion).
# Tgt is exported so the object carries its name: the check below asserts the
# recovered source labels Tgt (rather than an orphan EQU), and an unexported
# label leaves the object nameless, so the fallback failed on every checkout
# without the private corpus.
FIXTURE = """         MACHINE 65816
         LONGA ON
         LONGI ON
SEGA     PROC
         EXPORT Tgt
         DC.L Tgt
Buf      DC.W 84
Tgt      DC.W 0
         DS.B 80
         ENDP
"""


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=600, errors="replace"
    )


def size4_sites(dumpiigs, path):
    out, cur = set(), -1
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = int(m.group(1))
            continue
        m = RELOC_RE.search(line)
        if m and int(m.group(1)) == 4 and int(m.group(2)) == 0:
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


def check_mediactl(args, inc) -> int:
    import corpus_location

    src_root = corpus_location.find_corpus()
    src = os.path.join(src_root, "GSToolbox", "MediaCtlTool", "MediaCtrlMgr.asm")
    if not os.path.isfile(src):
        return -1
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "MediaCtrlMgr.omf")
        back_s = os.path.join(td, "back.s")
        back = os.path.join(td, "back.omf")
        r = run([args.asmiigs, src, "-o", omf] + inc)
        if r.returncode != 0:
            print("NOTE: MediaCtrlMgr assemble failed; falling back to fixture")
            print((r.stderr or r.stdout)[-500:])
            return -1
        orig = size4_sites(args.dumpiigs, omf)
        need = MEDIA_R4
        if not need.issubset(orig):
            print("FAIL: MediaCtl R4 sites missing from original: %r" % sorted(need - orig))
            return 1
        r = run([args.deasmiigs, omf, "--equates", "--clean", "-o", back_s])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused MediaCtrlMgr\n" + (r.stderr or r.stdout)[-1500:])
            return 1
        text = open(back_s, encoding="utf-8", errors="replace").read()
        if re.search(r"^\s*OldPrefix\s+EQU\s+\$", text, re.M):
            print("FAIL: OldPrefix is orphan EQU (mid-MVN/NUL demotion)")
            return 1
        if re.search(r"^\s*DriverPath\s+EQU\s+\$", text, re.M):
            print("FAIL: DriverPath is orphan EQU (string-span/NUL demotion)")
            return 1
        if not re.search(r"^\s*OldPrefix\b", text, re.M):
            print("FAIL: OldPrefix label missing from body")
            return 1
        if not re.search(r"^\s*DriverPath\b", text, re.M):
            print("FAIL: DriverPath label missing from body")
            return 1
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode != 0:
            print("FAIL: MediaCtrlMgr reassembly failed\n" + (r.stderr or r.stdout)[-2000:])
            return 1
        rt = size4_sites(args.dumpiigs, back)
        lost = sorted(need - rt)
        if lost:
            print("FAIL: lost MediaCtl R4 sites %r" % lost)
            return 1
        print("PASS: MediaCtl R4 OldPrefix/DriverPath sites %s kept" % sorted(need))
        return 0


def check_fixture(args) -> int:
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "mvn.s")
        omf = os.path.join(td, "mvn.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        open(s, "w", newline="\n").write(FIXTURE)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture assemble\n" + (r.stdout or "") + (r.stderr or ""))
            return 1
        ra = size4_sites(args.dumpiigs, omf)
        if len(ra) < 1:
            print("FAIL: need >=1 R4 in fixture, got %r" % sorted(ra))
            return 1
        r = run([args.deasmiigs, omf, "--equates", "--clean", "-o", out])
        if r.returncode != 0:
            print("FAIL: deasm refused fixture\n" + (r.stdout or "") + (r.stderr or ""))
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        if re.search(r"^\s*Tgt\s+EQU\s+\$", text, re.M):
            print("FAIL: fixture Tgt is orphan EQU (mid-MVN/NUL demotion)")
            return 1
        if not re.search(r"^\s*Tgt\b", text, re.M):
            print("FAIL: fixture Tgt label missing")
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: fixture reassemble\n" + (r.stdout or "") + (r.stderr or ""))
            return 1
        rb = size4_sites(args.dumpiigs, rt)
        if ra != rb:
            print("FAIL: fixture R4 round-trip orig=%r back=%r" % (sorted(ra), sorted(rb)))
            return 1
        print("PASS: mid-MVN/NUL R4 fixture kept %d sites" % len(ra))
        return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    try:
        import corpus_location

        SRC = corpus_location.find_corpus()
        ORCA = corpus_location.find_orca()
        if SRC and ORCA:
            rc = check_mediactl(args, includes(SRC, ORCA))
            if rc >= 0:
                return rc
    except Exception as e:
        print("NOTE: corpus path unavailable (%s); using fixture" % e)
    return check_fixture(args)


if __name__ == "__main__":
    sys.exit(main())
