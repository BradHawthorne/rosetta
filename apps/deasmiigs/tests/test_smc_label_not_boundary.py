#!/usr/bin/env python3
"""A label referenced only by a self-modifying store is not an instruction boundary.  Ledger DSM-102.

Apple's MIDISynth NoteOn.aii patches a jump's operand in place:

        longm
        lda  Vvol
        and  #$7F               ; 16-bit: 29 7F 00
        ...
        sta  Vgvec+1            ; ***** self modify
        lda  Vvol
        and  #$7F
VGvec   jmp  div0               ; **** address gets modified

deasmiigs names the store's target (`NoteOn_L6`, the jmp's operand at $0680).
DSM-98 lets a relocation record keep the current width unless that reading
crosses a REFERENCED label -- and the 16-bit reading of `and #$007F / jmp`
crosses NoteOn_L6, whose only references are data stores.  So the straddle
rule narrowed `and #$7F` to 8-bit after `rep #$20`, the jmp decoded as
`brk #$4C / phb`, and its cRELOC at $0680 was lost.  Only control-flow
references (call, jump, branch, indirect, table) mark instruction boundaries.

Checks, on NoteOn.aii decoded native and default and reassembled:
  - the record at $0680 survives in both;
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
    src = find_src(gt, "midisynth/", "noteon.aii")
    if not src:
        print("FAIL: MIDISynth/NoteOn.aii not found")
        return 1
    inc = list(corpus_location.orca_utility_argument_flags(orca))
    for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"), os.path.join(orca, "m2defs"),
              os.path.join(src_root, "GS.OS", "Common"), os.path.join(src_root, "A.U.G", "Finder"),
              os.path.join(src_root, "GS.OS", "NetBoot", "Console"), os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
              src_root, gt, os.path.dirname(src)]:
        if os.path.isdir(d):
            inc += ["-I", d]

    fails = []
    want = [(1, 0x0680)]
    with tempfile.TemporaryDirectory(prefix="dsm102_") as td:
        omf = os.path.join(td, "noteon.omf")
        r = run([a.asmiigs, src, "-o", omf] + inc)
        if r.returncode:
            print("FAIL: NoteOn.aii did not assemble\n" + (r.stderr or r.stdout)[-600:])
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
                fails.append("%s: records lost %r" % (mode, lost))
            if [x[1] for x in segment_code(omf)] != [x[1] for x in segment_code(rt)]:
                fails.append("%s: code bytes changed" % mode)
            print("  %s: %d of %d records lost" % (mode, len(lost), len(want)))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a store-only label does not narrow the width; $0680 kept")
    return 0


if __name__ == "__main__":
    sys.exit(main())
