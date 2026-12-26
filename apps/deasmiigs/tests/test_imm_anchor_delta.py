#!/usr/bin/env python3
"""A relocated 16-bit immediate with an unnamed target keeps its record.  Ledger DSM-103.

Apple's Console driver (GS.OS/Drivers/Console.Driver/Console.aii) passes
status buffers as an address split across two registers:

        lda  #2
        ldx  #<fake_ct_parms     ; low word: cRELOC size=2 shift=0
        ldy  #^fake_ct_parms     ; bank word: cRELOC size=2 shift=-16

deasmiigs kept the `ldy #^` half (`#^data_00014D+$0003`, a landable anchor
plus delta) but not the `ldx` half: the immediate path tries a name exactly at
the target, then label-difference spellings, then a literal.  The target has
no name of its own, so it came out as `#data_00015F-data_00005F` (a
difference, absolute to the assembler) or `#$0102` -- four cRELOCs lost in
both entry widths ($04AA, $055A, $066B, $072D in segment 2).  The immediate
path now tries the same anchor plus delta before the difference spellings.

Checks, on Console.aii decoded native and default and reassembled:
  - the four `ldx #<` records survive in both;
  - the code bytes are unchanged in both.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, errors="replace")


def find_src(root, *needles):
    for r, _, files in os.walk(root):
        for f in files:
            p = os.path.join(r, f).replace("\\", "/").lower()
            if all(n.lower() in p for n in needles):
                return os.path.join(r, f)
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    scripts = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts")
    sys.path.insert(0, scripts)
    import corpus_location  # noqa: E402
    import omf_sites  # noqa: E402
    from corpus_roundtrip import segment_code  # noqa: E402

    src_root = corpus_location.find_corpus()
    orca = corpus_location.find_orca()
    if not src_root or not orca:
        print("SKIP: " + corpus_location.missing_message())
        return 0
    gt = os.path.join(src_root, "GSToolbox")
    src = find_src(os.path.join(src_root, "GS.OS"), "drivers/console.driver/", "console.aii")
    if not src:
        print("FAIL: Console.Driver/Console.aii not found")
        return 1
    inc = list(corpus_location.orca_utility_argument_flags(orca))
    for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"), os.path.join(orca, "m2defs"),
              os.path.join(src_root, "GS.OS", "Common"), os.path.join(src_root, "A.U.G", "Finder"),
              os.path.join(src_root, "GS.OS", "NetBoot", "Console"), os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
              src_root, gt, os.path.dirname(src)]:
        if os.path.isdir(d):
            inc += ["-I", d]

    fails = []
    want = [(2, 0x04AA), (2, 0x055A), (2, 0x066B), (2, 0x072D)]
    with tempfile.TemporaryDirectory(prefix="dsm103_") as td:
        omf = os.path.join(td, "console.omf")
        r = run([a.asmiigs, src, "-o", omf] + inc)
        if r.returncode:
            print("FAIL: Console.aii did not assemble\n" + (r.stderr or r.stdout)[-600:])
            return 1
        orig = omf_sites.reloc_sites(a.dumpiigs, omf)
        for s in want:
            if s not in orig:
                print("FAIL: the original object has no record at %r" % (s,))
                return 1
        for mode, extra in (("native", ["--native", "--longa", "--longi"]), ("default", [])):
            out, rt = os.path.join(td, mode + ".s"), os.path.join(td, mode + ".rt.omf")
            r = run([a.deasmiigs, omf, "-o", out] + extra)
            if r.returncode:
                print("FAIL: deasmiigs (%s)\n%s" % (mode, (r.stderr or r.stdout)[-800:]))
                return 1
            r = run([a.asmiigs, out, "-o", rt])
            if r.returncode:
                print("FAIL: reassemble (%s)\n%s" % (mode, (r.stderr or r.stdout)[-800:]))
                return 1
            _c, missing, _ad, wrong = omf_sites.compare(orig, omf_sites.reloc_sites(a.dumpiigs, rt))
            lost = [s for s in want if s in missing or s in wrong]
            if lost:
                fails.append("%s: ldx #< records lost %r" % (mode, lost))
            if [x[1] for x in segment_code(omf)] != [x[1] for x in segment_code(rt)]:
                fails.append("%s: code bytes changed" % mode)
            print("  %s: %d of %d records lost" % (mode, len(lost), len(want)))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: relocated immediates with unnamed targets keep their records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
