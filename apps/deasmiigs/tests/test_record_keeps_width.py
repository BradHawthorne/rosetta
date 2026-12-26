#!/usr/bin/env python3
"""A relocation record that agrees with the current width keeps it.  Ledger DSM-98.

Epson epson.asm's PrPicFile, decoded native (`--native --longa --longi`):

        lda  #false          ; A9 00 00   -- 16-bit, the source's own width
        sta  ourport         ; 85 C4

deasmiigs emitted `LONGA OFF / lda #$00 / LONGA ON` and decoded the rest of
the segment as `brk #$85 / bpl *-89 ...`.  dsm27_decide's straddle lookahead
narrowed the immediate: the 16-bit reading crosses `sub_003709`, a label the
misdecode itself had planted on the operand byte of `sta $C4`, one instruction
ahead (depth 1 vs 8).  The record check (DSM-90) said the next relocation
record AGREES with the 16-bit reading and cannot judge the 8-bit one, but a
record verdict could only switch widths, never keep one.  Three INTERSEG sites
were lost (seg33+$58/$CF/$1F1), and DSM-96's oracle counted it against native.

Checks:
  - the native decode keeps all three PrPicFile sites after reassembly;
  - it emits no `brk #$85` and no narrowed `lda #$00` there;
  - the default (emulation-entry) decode still loses nothing.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, errors="replace")


def find_asm(gt, *needles):
    for root, _, files in os.walk(gt):
        for f in files:
            p = os.path.join(root, f).replace("\\", "/").lower()
            if all(n.lower() in p for n in needles):
                return os.path.join(root, f)
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    scripts = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts")
    sys.path.insert(0, scripts)
    import corpus_location  # noqa: E402
    import omf_sites  # noqa: E402

    src_root = corpus_location.find_corpus()
    orca = corpus_location.find_orca()
    if not src_root or not orca:
        print("SKIP: " + corpus_location.missing_message())
        return 0
    gt = os.path.join(src_root, "GSToolbox")
    epson = find_asm(gt, "printerdrivers", "epson", "epson.asm")
    if not epson:
        print("FAIL: Epson epson.asm not found")
        return 1
    # The corpus sweep's arguments for this file (gsos_corpus.py): ORCA's
    # utility macros (PushWord and friends) plus the same ordered -I list.
    inc = list(corpus_location.orca_utility_argument_flags(orca))
    for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"), os.path.join(orca, "m2defs"),
              os.path.join(src_root, "GS.OS", "Common"), os.path.join(src_root, "A.U.G", "Finder"),
              os.path.join(src_root, "GS.OS", "NetBoot", "Console"), os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
              src_root, gt, os.path.dirname(epson)]:
        if os.path.isdir(d):
            inc += ["-I", d]

    fails = []
    sites = [(33, 0x58), (33, 0xCF), (33, 0x1F1)]
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "epson.omf")
        r = run([args.asmiigs, epson, "-o", omf] + inc)
        if r.returncode != 0:
            print("FAIL: epson.asm did not assemble\n" + (r.stderr or r.stdout)[-600:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        for s in sites:
            if s not in a:
                print("FAIL: the original object has no record at %r" % (s,))
                return 1
        for mode, extra in (("native", ["--native", "--longa", "--longi"]), ("default", [])):
            out, rt = os.path.join(td, mode + ".s"), os.path.join(td, mode + ".rt.omf")
            r = run([args.deasmiigs, omf, "-o", out] + extra)
            if r.returncode != 0:
                print("FAIL: deasmiigs refused epson (%s)\n%s" % (mode, (r.stderr or r.stdout)[-600:]))
                return 1
            r = run([args.asmiigs, out, "-o", rt])
            if r.returncode != 0:
                print("FAIL: emitted epson (%s) did not reassemble\n%s" % (mode, (r.stderr or r.stdout)[-600:]))
                return 1
            _c, missing, _ad, wrong = omf_sites.compare(a, omf_sites.reloc_sites(args.dumpiigs, rt))
            lost = sorted(set(missing) | set(wrong))
            if mode == "native":
                for s in sites:
                    if s in lost:
                        fails.append("native lost PrPicFile site %r" % (s,))
                text = open(out, encoding="latin-1").read()
                body = text.split("PrPicFile    PROC", 1)[-1].split("ENDP", 1)[0]
                if re.search(r"\bbrk\s+#\$85\b", body, re.I):
                    fails.append("native PrPicFile still decodes `brk #$85`")
                if re.search(r"LONGA OFF\s*\n\s*lda\s+#\$00\b", body, re.I):
                    fails.append("native PrPicFile still narrows `lda #false`")
            elif lost:
                fails.append("default decode lost %d site(s): %r" % (len(lost), lost[:4]))
            print("  %s: %d site(s) lost" % (mode, len(lost)))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a record that agrees with the current width keeps it; PrPicFile sites kept")
    return 0


if __name__ == "__main__":
    sys.exit(main())
