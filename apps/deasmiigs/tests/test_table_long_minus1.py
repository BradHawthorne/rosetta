#!/usr/bin/env python3
"""A four-byte relocated table entry `dc.L Name-1` keeps its record.  Ledger DSM-100.

Apple's Setup patch (GSToolbox/Patch/Setup/setup.asm) builds tool call tables
for an RTL dispatch, so each entry is the routine's address minus one:

LocatorCallTable proc EXPORT
TheBeginning
        dc.L (TheEnd-TheBeginning)/4    ; call count + 1
        dc.L TLBootInit-1
        dc.L 0
        ...

Decoded native, the whole segment is data and the address-table emitter claims
it as two-byte entries.  Its four-byte path (DSM-69/DSM-84) wrote `DL name`
only when a name sits exactly at the record's target; the target of
`TLBootInit-1` is the byte before a label, so the entry came out as
`DW $0073 / DW $0000` and the cRELOC was lost -- once in each of Setup's three
call tables (seg3/4/5 + $4).  The byte-run emitter already spells such a field
`name-1` or as an anchor plus delta (dsm51_reloc_field); the table now asks it
too.  A synthetic table does not reach this emitter (its entries must already
point at code or symbols), so the gate uses Apple's file.

Checks, on setup.asm decoded native and default and reassembled:
  - the three call-table records survive in both;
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


def find_asm(root, *needles):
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
    setup = find_asm(gt, "patch/setup/", "setup.asm")
    if not setup:
        print("FAIL: Patch/Setup/setup.asm not found")
        return 1
    # The corpus sweep's arguments for this file (gsos_corpus.py).
    inc = list(corpus_location.orca_utility_argument_flags(orca))
    for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"), os.path.join(orca, "m2defs"),
              os.path.join(src_root, "GS.OS", "Common"), os.path.join(src_root, "A.U.G", "Finder"),
              os.path.join(src_root, "GS.OS", "NetBoot", "Console"), os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
              src_root, gt, os.path.dirname(setup)]:
        if os.path.isdir(d):
            inc += ["-I", d]

    fails = []
    want = [(3, 0x04), (4, 0x04), (5, 0x04)]
    with tempfile.TemporaryDirectory(prefix="dsm100_") as td:
        omf = os.path.join(td, "setup.omf")
        r = run([a.asmiigs, setup, "-o", omf] + inc)
        if r.returncode:
            print("FAIL: setup.asm did not assemble\n" + (r.stderr or r.stdout)[-600:])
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
                fails.append("%s: call-table records lost %r" % (mode, lost))
            if [x[1] for x in segment_code(omf)] != [x[1] for x in segment_code(rt)]:
                fails.append("%s: code bytes changed" % mode)
            print("  %s: %d of %d call-table records lost" % (mode, len(lost), len(want)))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: dc.L Name-1 call-table entries keep their records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
