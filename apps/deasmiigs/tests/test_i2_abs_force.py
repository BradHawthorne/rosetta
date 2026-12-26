#!/usr/bin/env python3
"""ABS/BIT INTERSEG demoted to DB — force abs16 + resync. Ledger DSM-33.

Epson SkipBLine is the archetype: after CalcPoPi RTS the flow tracer leaves
`bit SpeDens` / `bit Vsizing` unpainted; DSM-70 demotes the size=2 INTERSEG
sites to data and the emit walk turns the run into `DB $2C` / `DB "0n,."`,
losing the Vsizing I2. Same shape on IW BitMapDrvr and JMP/JSR abs stubs.

This gate uses GSToolbox PrinterDrivers/Epson/epson.asm when the corpus is
configured. Fail-before: seg5+$020E (now $021A, ASM-85) I2 missing. Pass-after: that site kept;
emitted source has `bit`/`!&SEGREF` near SkipBLine rather than `DB "0n,."`.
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
    for root, _, files in os.walk(os.path.join(gt, "PrinterDrivers", "Epson")):
        for f in files:
            if f.lower() == "epson.asm":
                path = os.path.join(root, f)
                break
    if not path:
        print("FAIL: GSToolbox PrinterDrivers/Epson/epson.asm not found")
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

    sites = [(5, 0x21A), (5, 0x243)]   # +$C since ASM-85 (nested macro lines restored)
    fails = []
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "epson.omf")
        out = os.path.join(td, "epson.s")
        rt = os.path.join(td, "epson.rt.omf")
        r = run([args.asmiigs, path, "-o", omf] + inc)
        if r.returncode != 0:
            print("FAIL: epson.asm did not assemble\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        for site in sites:
            if site not in a or a[site][3] or a[site][:3] != ("I", 2, 0):
                print("FAIL: expected non-SUPER I2 at %r, got %r" % (site, a.get(site)))
                return 1

        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused epson\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(out, encoding="latin-1").read()
        if re.search(r'DB\s+"0[nUt\[]', text) and not re.search(
            r"\bbit\b\s+!?&SEGREF\(DataBitMap,\$002[CE]\)", text, re.I
        ):
            fails.append('emitted DB "0.." without bit &SEGREF(DataBitMap) recovery')
        if not re.search(r"\bbit\b\s+!?&SEGREF", text, re.I):
            fails.append("missing bit &SEGREF in recovered source")

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: emitted epson did not reassemble\n" + (r.stderr or r.stdout)[-800:])
            return 1
        b = omf_sites.reloc_sites(args.dumpiigs, rt)
        correct, missing, added, wrong = omf_sites.compare(a, b)
        for site in sites:
            if site in missing:
                fails.append("lost I2 site %r after round-trip" % (site,))

        if fails:
            print("FAIL:")
            for f in fails:
                print(" -", f)
            return 1

        print(
            "PASS: Epson seg5+$021A/$0243 I2 kept; bit &SEGREF present; "
            "no DB \"0n,.\" SpeDens swallow"
        )
        return 0


if __name__ == "__main__":
    sys.exit(main())
