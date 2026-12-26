#!/usr/bin/env python3
"""I2 after toolbox LDX #$tttt / jsl under 8-bit X walk. Ledger DSM-33.

tl's TLStartAndStop ResetIt is the archetype: with the emit walk still at
LONGI OFF, `ldx #$1002 / jsl $E10000 / lda #UserDummyTable` becomes
`ldx #$02 / bpl / brk / sbc ($A9,X) / brk #$00`. Code bytes match; the
size=2 shift=0 cINTERSEG at the LDA site is lost.

DSM-90 record agreement must outrank a wrong-width straddle label on the
`jsl` bank byte (tie-only DSM-90 kept 8-bit X when depths were 7 vs 3).

This gate uses the GSToolbox `tl/tl.asm` module when the corpus is
configured (same discovery as reloc_fidelity). Fail-before: seg11+$0041
I2 missing. Pass-after: that site kept; emitted source has lda #&SEGREF
(or UserDummy) near the ResetIt tool-call run rather than sbc ($A9,X).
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

    path = None
    gt = os.path.join(src_root, "GSToolbox")
    for root, _, files in os.walk(os.path.join(gt, "tl")):
        for f in files:
            if f.lower() == "tl.asm":
                path = os.path.join(root, f)
                break
    if not path:
        print("FAIL: GSToolbox/tl/tl.asm not found under corpus")
        return 1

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
        gt,
        os.path.dirname(path),
    ]:
        if os.path.isdir(d):
            inc += ["-I", d]

    site = (11, 0x41)
    fails = []
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "tl.omf")
        out = os.path.join(td, "tl.s")
        rt = os.path.join(td, "tl.rt.omf")
        r = run([args.asmiigs, path, "-o", omf] + inc)
        if r.returncode != 0:
            print("FAIL: tl.asm did not assemble\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        if site not in a or a[site][3]:
            print(
                "FAIL: expected non-SUPER I2 at TLStartAndStop seg11+$0041, "
                "got %r" % (a.get(site),)
            )
            return 1
        if a[site][:3] != ("I", 2, 0):
            print("FAIL: site signature changed unexpectedly: %r" % (a[site],))
            return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused tl\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(out, encoding="latin-1").read()
        if re.search(r"sbc\s+\(\$A9", text, re.I) and not re.search(
            r"lda\s+#(&SEGREF|UserDummy)", text, re.I
        ):
            fails.append(
                "emitted source still has sbc ($A9,X) desync without "
                "lda #&SEGREF/UserDummy recovery"
            )

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted tl did not reassemble\n" + (r.stderr or r.stdout)[-800:])
            return 1
        b = omf_sites.reloc_sites(args.dumpiigs, rt)
        correct, missing, added, wrong = omf_sites.compare(a, b)
        if site in missing:
            fails.append(
                "TLStartAndStop seg11+$0041 I2 missing after round trip "
                "(tool-call X-width desync ate lda #UserDummyTable)"
            )
        # Bank-word companion at $48 must also remain (shift=-16).
        bank = (11, 0x48)
        if bank in a and not a[bank][3] and bank in missing:
            fails.append("companion I2/-16 at seg11+$0048 also missing")

    if fails:
        print("FAIL: " + "\nFAIL: ".join(fails))
        return 1
    print(
        "PASS: tl ResetIt tool-call keeps seg11+$0041 I2 (and $0048 I2/-16); "
        "lda # recovery intact"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
