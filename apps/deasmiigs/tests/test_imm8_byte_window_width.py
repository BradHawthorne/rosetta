#!/usr/bin/env python3
"""A `#<` / `#>` record fixes the immediate's width.  Ledger DSM-106.

DSM-105 taught the 8-bit immediate to spell a size-1 shift-0 or shift-8
record as `#<target` / `#>target`.  Decoded with `--native --longa --longi`
an 8-bit routine with no SEP of its own never reaches that spelling:

        ldx  #<My          ; A2 lo     cRELOC size=1 shift=0
        ldy  #>My          ; A0 hi     cRELOC size=1 shift=-8

The 16-bit walk reads `ldx #` as three bytes, so the record sits under an
operand of the wrong size.  DSM-70 then believed the object over the decode
and demoted both instructions to `DB $A2,$0F,$A0,$00`, losing both records.
DSM-33 already resolved the same contradiction for the bank byte (a size-1
shift=-16 record after an immediate opcode forces the two-byte reading);
the low and high bytes are the same evidence and now get the same answer.

Checks, on an 8-bit routine assembled with LONGA/LONGI OFF and no SEP,
decoded native (16-bit asserted) and default and reassembled:
  - the `#<`/`#>` records, intra- and intersegment, all survive;
  - the code bytes are unchanged;
  - Apple NetBoot console.aii native loses none of its 40 pair records
    (33 before) and keeps its code bytes.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SYNTH = ("\t\tMACHINE\tM65816\n\t\tLONGA\tOFF\n\t\tLONGI\tOFF\n"
         "Other\t\tPROC\tEXPORT\n\t\trts\n\t\tENDP\n"
         "WX\t\tPROC\tEXPORT\n\t\tldx\t$E4\n\t\tstx\tMy+1\n"
         "\t\tldx\t#<My\n\t\tldy\t#>My\n\t\tlda\t#$0D\n\t\tjsr\tOther\n"
         "\t\tlda\t#<&SEGREF(Dat,$0128)\n\t\tsta\t$E4\n"
         "\t\tlda\t#>&SEGREF(Dat,$0128)\n\t\tsta\t$E5\n\t\trts\n"
         "My\t\tdc.b\t1\n\t\tds.b\t1\n\t\tENDP\n"
         "Dat\t\tPROC\n\t\tds.b\t$200\n\t\tENDP\n\t\tEND\n")

# NetBoot console.aii: the ldx #< / ldy #> pairs (as in DSM-105's gate).
APPLE = [(20, 6), (20, 8), (21, 36), (21, 40), (23, 26), (23, 28), (28, 613), (28, 620),
         (28, 683), (28, 685), (28, 700), (28, 702), (29, 50), (29, 52), (29, 76), (29, 78),
         (29, 96), (29, 98), (29, 123), (29, 125), (31, 24), (31, 26), (32, 26), (32, 28),
         (33, 107), (33, 109), (33, 118), (33, 120), (33, 156), (33, 158), (33, 174), (33, 176),
         (33, 210), (33, 212), (33, 225), (33, 227), (33, 267), (33, 269), (33, 287), (33, 289)]
NATIVE_MAX_LOST = 0

MODES = (("native", ["--native", "--longa", "--longi"]), ("default", []))


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, errors="replace")


def find_src(root, *needles):
    for r, _, files in os.walk(root):
        for f in files:
            p = os.path.join(r, f).replace("\\", "/").lower()
            if all(n.lower() in p for n in needles):
                return os.path.join(r, f)
    return None


def roundtrip(a, td, tag, omf, extra):
    out, rt = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".rt.omf")
    r = run([a.deasmiigs, omf, "-o", out] + extra)
    if r.returncode:
        return None, "deasmiigs failed: " + (r.stderr or r.stdout)[-400:]
    r = run([a.asmiigs, out, "-o", rt])
    if r.returncode:
        return None, "reassembly failed: " + (r.stderr or r.stdout)[-400:]
    return rt, None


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

    def code(o):
        return [x[1] for x in segment_code(o) or []]

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm106_") as td:
        s, omf = os.path.join(td, "synth.s"), os.path.join(td, "synth.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SYNTH)
        r = run([a.asmiigs, s, "-o", omf])
        if r.returncode:
            print("FAIL: synthetic source did not assemble\n" + (r.stderr or r.stdout)[-400:])
            return 1
        orig = omf_sites.reloc_sites(a.dumpiigs, omf)
        byte_sites = {k for k, v in orig.items() if v[1] == 1}
        if len(byte_sites) != 4:
            print("FAIL: synthetic object has %d size-1 records, want 4: %r" % (len(byte_sites), orig))
            return 1
        for mode, extra in MODES:
            rt, err = roundtrip(a, td, "synth_" + mode, omf, extra)
            if err:
                fails.append("synthetic %s: %s" % (mode, err))
                continue
            _c, missing, _ad, wrong = omf_sites.compare(orig, omf_sites.reloc_sites(a.dumpiigs, rt))
            lost = sorted(x for x in byte_sites if x in missing or x in wrong)
            if lost:
                fails.append("synthetic %s: #</#> records lost %r" % (mode, lost))
            if code(omf) != code(rt):
                fails.append("synthetic %s: code bytes changed" % mode)

        src_root = corpus_location.find_corpus()
        orca = corpus_location.find_orca()
        if not src_root or not orca:
            print("  Apple half skipped: " + corpus_location.missing_message())
        else:
            src = find_src(os.path.join(src_root, "GS.OS"), "netboot/console/", "console.aii")
            if not src:
                fails.append("NetBoot/Console/console.aii not found")
            else:
                inc = list(corpus_location.orca_utility_argument_flags(orca))
                for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"),
                          os.path.join(orca, "m2defs"), os.path.join(src_root, "GS.OS", "Common"),
                          os.path.join(src_root, "A.U.G", "Finder"),
                          os.path.join(src_root, "GS.OS", "NetBoot", "Console"),
                          os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
                          src_root, os.path.join(src_root, "GSToolbox"), os.path.dirname(src)]:
                    if os.path.isdir(d):
                        inc += ["-I", d]
                aomf = os.path.join(td, "console.omf")
                r = run([a.asmiigs, src, "-o", aomf] + inc)
                if r.returncode:
                    print("FAIL: console.aii did not assemble\n" + (r.stderr or r.stdout)[-600:])
                    return 1
                aorig = omf_sites.reloc_sites(a.dumpiigs, aomf)
                rt, err = roundtrip(a, td, "cons_native", aomf, MODES[0][1])
                if err:
                    fails.append("console native: %s" % err)
                else:
                    _c, missing, _ad, wrong = omf_sites.compare(aorig, omf_sites.reloc_sites(a.dumpiigs, rt))
                    lost = [x for x in APPLE if x in missing or x in wrong]
                    print("  console native: %d of %d #</#> records lost" % (len(lost), len(APPLE)))
                    if len(lost) > NATIVE_MAX_LOST:
                        fails.append("console native: %d records lost, want <= %d: %r" %
                                     (len(lost), NATIVE_MAX_LOST, lost))
                    if code(aomf) != code(rt):
                        fails.append("console native: code bytes changed")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: #< / #> records fix the 8-bit immediate's width")
    return 0


if __name__ == "__main__":
    sys.exit(main())
