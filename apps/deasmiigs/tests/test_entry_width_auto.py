#!/usr/bin/env python3
"""deasmiigs chooses an OMF object's entry width from its records.  Ledger DSM-107.

An OMF input was decoded from emulation entry (8/8) unless `--native
--longa --longi` was given.  DSM-96 measured that neither default is right
for every object: StdFile's `Common_Patched` decodes 8-bit as `ldy #$06 /
brk #$18` and loses two dispatch-table relocations, while NetBoot's
`atinit` (`machine m65C02`, `longa off`) and P8 break when decoded native.

The object says which.  A relocation record states "an operand of this size
starts here", and a wrong entry width moves the decoded operand boundaries
off the records.  With no width flag, deasmiigs now walks every segment
linearly under 8/8 and under 16/16 (following REP/SEP) and counts the
records that do not start an operand of matching size.  It enters 16/16
only when that reading contradicts strictly fewer records; a tie stays 8/8.
`--native`, `--longa`, `--longi` or `--cpu` other than 65816 keep their
meaning, and `--emulation` forces 8/8.  Over the 323 corpus invocations the
measure agreed with the round-trip best in 17 of 21 decisive objects and
never chose native where native changes the code bytes.

Checks:
  - a 16-bit routine with no REP (`ldx #$0800 / jsr Other / lda #Tab`),
    decoded with no flag, keeps every record and its code bytes and opens
    `LONGA ON`; with `--emulation` it opens `LONGA OFF`;
  - an 8-bit routine with no SEP (`ldx #<My / ldy #>My`), decoded with no
    flag, keeps every record and its code bytes;
  - Apple, no flag, code bytes kept and:
      ResourceMgr Resource.a and FSTs hfs.fst.main lose no record (each
      lost 2 from emulation entry, 0 native);
      StdFile sf.asm keeps the two dispatch-table records DSM-96 names
      (Common_Patched, segment 17, $38D and $3A9; they were $38E and $3AA
      until ASM-106 restored STRING ASIS after a `str` macro, dropping a stray
      length byte; segment 15 until ASM-161 gave the file-level records
      DataSegment and PopUpGlobals their own segments);
      NetBoot atinit.aii (65C02, emulation) loses no record.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

S16 = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\n"
       "Other\t\tPROC\tEXPORT\n\t\trts\n\t\tENDP\n"
       "Main\t\tPROC\tEXPORT\n\t\tldx\t#$0800\n\t\tjsr\tOther\n"
       "\t\tlda\t#Tab\n\t\tsta\t$10\n\t\tldy\t#Tab+2\n\t\tlda\t#$1234\n"
       "\t\tjsr\tOther\n\t\tlda\t#Tab+4\n\t\trts\n"
       "Tab\t\tdc.w\t1,2,3\n\t\tENDP\n\t\tEND\n")

S8 = ("\t\tMACHINE\tM65816\n\t\tLONGA\tOFF\n\t\tLONGI\tOFF\n"
      "Other\t\tPROC\tEXPORT\n\t\trts\n\t\tENDP\n"
      "WX\t\tPROC\tEXPORT\n\t\tldx\t$E4\n\t\tstx\tMy+1\n"
      "\t\tldx\t#<My\n\t\tldy\t#>My\n\t\tlda\t#$0D\n\t\tjsr\tOther\n\t\trts\n"
      "My\t\tdc.b\t1\n\t\tds.b\t1\n\t\tENDP\n\t\tEND\n")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, errors="replace")


def first_longa(path):
    for line in open(path, encoding="latin-1"):
        m = re.match(r"\s+LONGA\s+(ON|OFF)\b", line, re.I)
        if m:
            return m.group(1).upper()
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

    def code(o):
        return [x[1] for x in segment_code(o) or []]

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm107_") as td:
        def roundtrip(tag, omf, extra):
            out, rt = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".rt.omf")
            r = run([a.deasmiigs, omf, "-o", out] + extra)
            if r.returncode:
                return None, None, "deasmiigs failed: " + (r.stderr or r.stdout)[-400:]
            r = run([a.asmiigs, out, "-o", rt])
            if r.returncode:
                return out, None, "reassembly failed: " + (r.stderr or r.stdout)[-400:]
            return out, rt, None

        def check(tag, omf, extra, want_sites=None):
            orig = omf_sites.reloc_sites(a.dumpiigs, omf)
            out, rt, err = roundtrip(tag, omf, extra)
            if err:
                fails.append("%s: %s" % (tag, err))
                return out
            _c, missing, _ad, wrong = omf_sites.compare(orig, omf_sites.reloc_sites(a.dumpiigs, rt))
            lost = sorted(set(missing) | set(wrong))
            if want_sites is not None:
                lost = [x for x in want_sites if x in lost]
            print("  %s: %d record(s) lost" % (tag, len(lost)))
            if lost:
                fails.append("%s: records lost %r" % (tag, lost[:12]))
            if code(omf) != code(rt):
                fails.append("%s: code bytes changed" % tag)
            return out

        for tag, src in (("s16", S16), ("s8", S8)):
            s, omf = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".omf")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = run([a.asmiigs, s, "-o", omf])
            if r.returncode:
                print("FAIL: %s did not assemble\n%s" % (tag, (r.stderr or r.stdout)[-400:]))
                return 1
            out = check(tag + "_auto", omf, [])
            if tag == "s16":
                if out and os.path.exists(out) and first_longa(out) != "ON":
                    fails.append("s16_auto: output opens LONGA %s, want ON" % first_longa(out))
                eo = os.path.join(td, "s16_emul.s")
                r = run([a.deasmiigs, omf, "-o", eo, "--emulation"])
                if r.returncode:
                    fails.append("--emulation rejected: " + (r.stderr or r.stdout)[-300:])
                elif first_longa(eo) != "OFF":
                    fails.append("s16 --emulation: output opens LONGA %s, want OFF" % first_longa(eo))

        src_root = corpus_location.find_corpus()
        orca = corpus_location.find_orca()
        if not src_root or not orca:
            print("  Apple half skipped: " + corpus_location.missing_message())
        else:
            gt = os.path.join(src_root, "GSToolbox")
            inc = list(corpus_location.orca_utility_argument_flags(orca))
            for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"),
                      os.path.join(orca, "m2defs"), os.path.join(src_root, "GS.OS", "Common"),
                      os.path.join(src_root, "A.U.G", "Finder"),
                      os.path.join(src_root, "GS.OS", "NetBoot", "Console"),
                      os.path.join(src_root, "GS.OS", "NetBoot", "Logon"), src_root, gt]:
                if os.path.isdir(d):
                    inc += ["-I", d]
            cases = [
                ("stdfile", os.path.join(gt, "StdFile", "sf.asm"), [(17, 0x38D), (17, 0x3A9)]),
                ("resource", os.path.join(gt, "ResourceMgr", "Resource.a"), None),
                ("hfs", os.path.join(src_root, "GS.OS", "FSTs", "HFS", "hfs.fst.main"), None),
                ("atinit", os.path.join(src_root, "GS.OS", "NetBoot", "ATInit", "atinit.aii"), None),
            ]
            for tag, src, want in cases:
                if not os.path.exists(src):
                    fails.append("%s: %s not found" % (tag, src))
                    continue
                omf = os.path.join(td, tag + ".omf")
                r = run([a.asmiigs, src, "-o", omf] + inc + corpus_location.makefile_defines(src) +
                        ["-I", os.path.dirname(src)])
                if r.returncode:
                    print("FAIL: %s did not assemble\n%s" % (tag, (r.stderr or r.stdout)[-600:]))
                    return 1
                if want:
                    orig = omf_sites.reloc_sites(a.dumpiigs, omf)
                    absent = [x for x in want if x not in orig]
                    if absent:
                        print("FAIL: %s has no record at %r" % (tag, absent))
                        return 1
                check(tag + "_auto", omf, [], want)
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: the entry width follows the object's relocation records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
