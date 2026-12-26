#!/usr/bin/env python3
"""LW StatusLaser sta/lda/ldx #String + ADB INITSKI ldx #^ bank.

Ledger DSM-33.  ControlMgr IMM16 cluster force widened an honest 8-bit
`lda #CReturn` ahead of `sta String` / `lda #String` / `ldx #^String`,
eating A9 0D 8D and landing on String's $82 as BRL (three R2/R2/-16
losses).  The same widen turned ADB's 8-bit `ldx #^INTSRQ` (I1/-16 after
SEP #$10) into `ldx #$8E8E`, losing two bankword INTERSEGs.

Guard: when DSM-90 says the current 8-bit IMM already agrees with the
next record, do not force 16-bit for a later IMM16 cluster.

Fail-before: LW seg10+$002A/$002F/$0032 missing; ADB seg2+$0020/$002B
missing; emit has brl *-15xxx / DB $9E..$8E.  Pass-after: those five
sites kept; emit has sta String / lda #String / ldx #^String and
ldx #^&SEGREF.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=300, errors="replace"
    )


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

    scripts = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"
    )
    sys.path.insert(0, scripts)
    import corpus_location  # noqa: E402
    import omf_sites  # noqa: E402

    src_root = corpus_location.find_corpus()
    orca = corpus_location.find_orca()
    if not src_root or not orca:
        print("SKIP: " + corpus_location.missing_message())
        return 0

    gt = os.path.join(src_root, "GSToolbox")
    lw = find_asm(gt, "printer", "lw", "lw.asm")
    adb = find_asm(gt, "adb", "adb.asm")
    if not lw or not adb:
        print("FAIL: LW or ADB asm not found")
        return 1

    # ORCA's AppleUtil M16.Util stands in for Apple's MPW M16.UTIL: its macros take ORCA argument
    # grammar, as the corpus harness passes it (ledger ASM-244: with MPW grammar ORCA's `str` is an
    # Operand Syntax error; before, silently one byte).
    inc = list(corpus_location.orca_utility_argument_flags(orca))
    for d in [
        os.path.join(orca, "AInclude"),
        os.path.join(orca, "AppleUtil"),
        os.path.join(orca, "m2defs"),
        os.path.join(src_root, "GS.OS", "Common"),
        os.path.join(src_root, "A.U.G", "Finder"),
        os.path.join(src_root, "GS.OS", "NetBoot", "Console"),
        os.path.join(src_root, "GS.OS", "NetBoot", "Logon"),
        src_root,
        gt,
    ]:
        if os.path.isdir(d):
            inc += ["-I", d]

    fails = []
    with tempfile.TemporaryDirectory() as td:
        # --- LW StatusLaser ---
        omf = os.path.join(td, "lw.omf")
        out = os.path.join(td, "lw.s")
        rt = os.path.join(td, "lw.rt.omf")
        r = run([args.asmiigs, lw, "-o", omf] + inc + ["-I", os.path.dirname(lw)])
        if r.returncode != 0:
            print("FAIL: lw.asm did not assemble\n" + (r.stderr or r.stdout)[-600:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        lw_sites = [(10, 0x2A), (10, 0x2F), (10, 0x32)]
        for site, expect in zip(lw_sites, [("R", 2, 0), ("R", 2, 0), ("R", 2, -16)]):
            got = a.get(site)
            if not got or got[3] or got[:3] != expect:
                print("FAIL: expected %s at %r, got %r" % (expect, site, got))
                return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused lw\n" + (r.stderr or r.stdout)[-600:])
            return 1
        text = open(out, encoding="latin-1").read()
        if not re.search(r"\bsta\b\s+!?String\b", text, re.I):
            fails.append("LW missing sta String")
        if not re.search(r"\blda\b\s+#String\b", text, re.I):
            fails.append("LW missing lda #String")
        if not re.search(r"\bldx\b\s+#\^String\b", text, re.I):
            fails.append("LW missing ldx #^String")
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted lw did not reassemble\n" + (r.stderr or r.stdout)[-600:])
            return 1
        b = omf_sites.reloc_sites(args.dumpiigs, rt)
        _c, missing, _ad, _w = omf_sites.compare(a, b)
        for site in lw_sites:
            if site in missing:
                fails.append("LW lost site %r" % (site,))

        # --- ADB INITSKI ---
        omf = os.path.join(td, "adb.omf")
        out = os.path.join(td, "adb.s")
        rt = os.path.join(td, "adb.rt.omf")
        r = run([args.asmiigs, adb, "-o", omf] + inc + ["-I", os.path.dirname(adb)])
        if r.returncode != 0:
            print("FAIL: adb.asm did not assemble\n" + (r.stderr or r.stdout)[-600:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        adb_sites = [(2, 0x20), (2, 0x2B)]
        for site in adb_sites:
            got = a.get(site)
            if not got or got[3] or got[:3] != ("I", 1, -16):
                print("FAIL: expected I1/-16 at %r, got %r" % (site, got))
                return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused adb\n" + (r.stderr or r.stdout)[-600:])
            return 1
        text = open(out, encoding="latin-1").read()
        if not re.search(r"\bldx\b\s+#\^(&SEGREF|\w)", text, re.I):
            fails.append("ADB missing ldx #^ bankword form")
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted adb did not reassemble\n" + (r.stderr or r.stdout)[-600:])
            return 1
        b = omf_sites.reloc_sites(args.dumpiigs, rt)
        _c, missing, _ad, _w = omf_sites.compare(a, b)
        for site in adb_sites:
            if site in missing:
                fails.append("ADB lost site %r" % (site,))

    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print(
        "PASS: LW StatusLaser R2/R2/-16 String sites kept; "
        "ADB INITSKI I1/-16 bankword sites kept"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
