#!/usr/bin/env python3
"""A block move's relocated bank bytes keep their records.  Ledger DSM-104.

Apple's AppleDisk5.25 driver copies status blocks between its code and its
driver_data segment:

        ldx  #xtra_dstat1
        ldy  #dstat1
        mvn  xtra_dstat1,dstat1     ; bank bytes: one-byte records, shift -16

Each bank byte whose operand is an address gets a one-byte cRELOC or
cINTERSEG with shift -16.  DSM-70 accepts a record as an operand only when it
starts right after an opcode and fills the rest of the instruction; a bank
byte is one byte at opcode+1 or +2 of a three-byte instruction, so the whole
mvn was marked data and emitted as DB, and its records were lost.  The
formatter, for its part, printed both banks as literals.  Now a one-byte
record on a block-move bank byte is an operand, and the bank is spelled as an
address: a label, or &SEGREF(seg,off) (asmiigs ASM-88).

Checks, on AppleDisk5.25.src decoded native and default and reassembled:
  - native: all six block-move bank records survive;
  - default: the four in segment 12 survive.  Segment 11's mvn ($40) is not
    reached as code in emulation entry (`lda #$0001` before it reads as
    8-bit), so it stays in a data run -- a width question, not this one;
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
    src = find_src(os.path.join(src_root, "GS.OS"), "drivers/appledisk5.25/", "appledisk5.25.src")
    if not src:
        print("FAIL: AppleDisk5.25/AppleDisk5.25.src not found")
        return 1
    inc = list(corpus_location.orca_utility_argument_flags(orca))
    for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"), os.path.join(orca, "m2defs"),
              os.path.join(src_root, "GS.OS", "Common"), os.path.join(src_root, "A.U.G", "Finder"),
              os.path.join(src_root, "GS.OS", "NetBoot", "Console"), os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
              src_root, gt, os.path.dirname(src)]:
        if os.path.isdir(d):
            inc += ["-I", d]

    fails = []
    seg12 = [(12, 0x6B), (12, 0xC3), (12, 0x138), (12, 0x1C5)]
    want_by_mode = {"native": [(11, 0x41), (11, 0x42)] + seg12, "default": seg12}
    want = want_by_mode["native"]
    with tempfile.TemporaryDirectory(prefix="dsm104_") as td:
        omf = os.path.join(td, "ad525.omf")
        r = run([a.asmiigs, src, "-o", omf] + inc)
        if r.returncode:
            print("FAIL: AppleDisk5.25.src did not assemble\n" + (r.stderr or r.stdout)[-600:])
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
            lost = [s for s in want_by_mode[mode] if s in missing or s in wrong]
            if lost:
                fails.append("%s: block-move records lost %r" % (mode, lost))
            if [x[1] for x in segment_code(omf)] != [x[1] for x in segment_code(rt)]:
                fails.append("%s: code bytes changed" % mode)
            print("  %s: %d of %d records lost" % (mode, len(lost), len(want_by_mode[mode])))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: block-move bank records survive")
    return 0


if __name__ == "__main__":
    sys.exit(main())
