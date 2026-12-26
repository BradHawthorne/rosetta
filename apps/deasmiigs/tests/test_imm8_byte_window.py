#!/usr/bin/env python3
"""A relocated 8-bit immediate keeps its `#<` / `#>` record.  Ledger DSM-105.

Apple's NetBoot console passes a string address split across two eight-bit
index registers (cons.macros, `WriteStr`):

        ldx  #<&Str        ; cRELOC size=1 shift=0  (low byte)
        ldy  #>&Str        ; cRELOC size=1 shift=-8 (high byte)

The eight-bit immediate path in deasmiigs knew only the bank byte
(`#^`, shift=-16).  The other two byte windows always fell to a literal
(`ldx #$0F`), so every such pair lost both records: 40 of the 40 sites both
entry widths lose in NetBoot/Console/console.aii are these pairs.  The path
now spells a size-1 record that starts at the operand and matches its byte as
`#<target` or `#>target`, with the target named exactly or as a landable
anchor plus delta (`#<Buf+$0003`; asmiigs records the whole address either
way).  The same pair into another segment (`lda #wrtparms / lda #>wrtparms`
in WrtCStg, a size-1 cINTERSEG with shift 0 or -8) is spelled
`#<&SEGREF(seg,off)` / `#>&SEGREF(seg,off)`.

Checks:
  - synthetic: `sep #$30` then `ldx #<Buf / ldy #>Buf / ldx #<Buf+3 /
    ldy #>Buf+3` and the intersegment pair `lda #<&SEGREF(Dat,$0128) /
    lda #>&SEGREF(Dat,$0128)`, decoded native and default and reassembled: every record
    survives and the code bytes are unchanged;
  - Apple: console.aii decoded by default keeps every `#<`/`#>` record of the
    original and its code bytes; native keeps the code bytes and loses no
    more of those records than before (it still decodes a few routines at
    the wrong width, which is not this unit).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SYNTH = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\n"
         "Code\t\tPROC\tEXPORT\n\t\tsep\t#$30\n\t\tLONGA\tOFF\n\t\tLONGI\tOFF\n"
         "\t\tldx\t#<Buf\n\t\tldy\t#>Buf\n\t\tldx\t#<Buf+3\n\t\tldy\t#>Buf+3\n"
         "\t\tlda\t#<Buf\n\t\tlda\t#<&SEGREF(Dat,$0128)\n\t\tlda\t#>&SEGREF(Dat,$0128)\n"
         "\t\trep\t#$30\n\t\tLONGA\tON\n\t\tLONGI\tON\n\t\trts\n"
         "\t\tds.b\t$200\nBuf\t\tdc.b\t1,2,3,4,5,6\n\t\tENDP\n"
         "Dat\t\tPROC\n\t\tds.b\t$200\n\t\tENDP\n\t\tEND\n")

# NetBoot console.aii: the ldx #< / ldy #> pairs (size-1 shift 0 / shift -8).
APPLE = [(20, 6), (20, 8), (21, 36), (21, 40), (23, 26), (23, 28), (28, 613), (28, 620),
         (28, 683), (28, 685), (28, 700), (28, 702), (29, 50), (29, 52), (29, 76), (29, 78),
         (29, 96), (29, 98), (29, 123), (29, 125), (31, 24), (31, 26), (32, 26), (32, 28),
         (33, 107), (33, 109), (33, 118), (33, 120), (33, 156), (33, 158), (33, 174), (33, 176),
         (33, 210), (33, 212), (33, 225), (33, 227), (33, 267), (33, 269), (33, 287), (33, 289)]
NATIVE_LOST_BEFORE = 40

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
    with tempfile.TemporaryDirectory(prefix="dsm105_") as td:
        s, omf = os.path.join(td, "synth.s"), os.path.join(td, "synth.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SYNTH)
        r = run([a.asmiigs, s, "-o", omf])
        if r.returncode:
            print("FAIL: synthetic source did not assemble\n" + (r.stderr or r.stdout)[-400:])
            return 1
        orig = omf_sites.reloc_sites(a.dumpiigs, omf)
        if len(orig) != 7:
            print("FAIL: synthetic object has %d records, want 7: %r" % (len(orig), orig))
            return 1
        for mode, extra in MODES:
            rt, err = roundtrip(a, td, "synth_" + mode, omf, extra)
            if err:
                fails.append("synthetic %s: %s" % (mode, err))
                continue
            _c, missing, _ad, wrong = omf_sites.compare(orig, omf_sites.reloc_sites(a.dumpiigs, rt))
            if missing or wrong:
                fails.append("synthetic %s: records lost %r wrong %r" % (mode, missing, wrong))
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
                absent = [x for x in APPLE if x not in aorig]
                if absent:
                    print("FAIL: the original object has no record at %r" % absent)
                    return 1
                for mode, extra in MODES:
                    rt, err = roundtrip(a, td, "cons_" + mode, aomf, extra)
                    if err:
                        fails.append("console %s: %s" % (mode, err))
                        continue
                    _c, missing, _ad, wrong = omf_sites.compare(aorig, omf_sites.reloc_sites(a.dumpiigs, rt))
                    lost = [x for x in APPLE if x in missing or x in wrong]
                    print("  console %s: %d of %d #</#> records lost" % (mode, len(lost), len(APPLE)))
                    if mode == "default" and lost:
                        fails.append("console default: records lost %r" % lost)
                    if mode == "native" and len(lost) >= NATIVE_LOST_BEFORE:
                        fails.append("console native: %d records lost, no better than before" % len(lost))
                    if code(aomf) != code(rt):
                        fails.append("console %s: code bytes changed" % mode)
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: relocated 8-bit immediates keep their #< / #> records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
