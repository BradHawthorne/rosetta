#!/usr/bin/env python3
"""QDAux R3 mid-DB ADR + WindMgr PEA Label+$80000000>>16.

DSM-33 SUPER residual (2026-09-06 CT):

1. QDAux_qdaux seg10+$00D8/$00E6 R3* -- dsm51_reloc_field offered
   landable anchor+$delta only for sz==2, so `A8 BF <addr3>` stayed inside
   a DB run as literal bytes and dropped SUPER R3.  Pass: ADR anchor+$delta.

2. WindMgr_NewCalls seg13+$0611 R2* -- `pea Label+$80000000>>16` became
   `pea $8000` (literal).  Pass: look-ahead PEA names Label and spell the
   Apple bank-flag idiom so SUPER R2 returns.

Fail-before: each site missing after round-trip. Pass-after: all kept.

Corrected with ASM-66 (2026-10-28): check 2 demanded a SUPER shift-0 record in
the original, which was the defect -- the pushed word relocated as an address.
It now demands the shift -16 record, before and after the round trip.

Corrected with DSM-95 (2026-10-28): check 1 demanded the `ADR` SPELLING of the
data-run fallback.  Once GetSysIcon is traced as the tool dispatcher enters it
those bytes are the instruction `lda >anchor+$0002,X`, which names the same
field; the R3 survival check is unchanged.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(
    0,
    os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"
    ),
)
import omf_sites  # noqa: E402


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

    import corpus_location

    src_root = corpus_location.find_corpus()
    orca = corpus_location.find_orca()
    if not src_root or not orca:
        print("SKIP: " + corpus_location.missing_message())
        return 0

    GT = os.path.join(src_root, "GSToolbox")
    qdaux = os.path.join(GT, "QDAux", "qdaux.asm")
    wind = os.path.join(GT, "WindMgr", "NewCalls.asm")
    for p, label in ((qdaux, "qdaux.asm"), (wind, "NewCalls.asm")):
        if not os.path.isfile(p):
            print("FAIL: %s not found at %s" % (label, p))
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
        GT,
    ]:
        if os.path.isdir(d):
            inc += ["-I", d]

    qd_offs = (0xD8, 0xE6)
    wind_off = 0x615   # +4 since ASM-85 (nested macro lines restored)
    fails = []

    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "qd.omf")
        back_s = os.path.join(td, "qd.s")
        back = os.path.join(td, "qd.back.omf")
        r = run([args.asmiigs, qdaux, "-o", omf] + inc + ["-I", os.path.dirname(qdaux)])
        if r.returncode:
            print("FAIL: assemble qdaux\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        for off in qd_offs:
            site = a.get((10, off))
            if not site or site[0] != "R" or site[1] != 3 or not site[3]:
                print("FAIL: original QDAux missing SUPER R3 at seg10+$%04X" % off)
                return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs qdaux refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        if re.search(r"DB\s+\$A8,\$BF,\$92,\$01,\$00", text, re.I):
            fails.append("QDAux still swallows $00D8 addr bytes in DB run")
        if re.search(r"DB\s+\$A8,\$BF,\$72,\$01,\$00", text, re.I):
            fails.append("QDAux still swallows $00E6 addr bytes in DB run")
        # The field as data (`ADR anchor+$0002`) or -- once the code around it
        # decodes (DSM-95) -- as the operand it is (`lda >anchor+$0002,X`).
        if not re.search(r"(\bADR\s+|>)\w+\+\$0002\b", text, re.I):
            fails.append("QDAux names neither ADR nor >anchor+$0002")
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode:
            fails.append("QDAux reassembly failed")
        else:
            b = omf_sites.reloc_sites(args.dumpiigs, back)
            for off in qd_offs:
                if (10, off) not in b:
                    fails.append("QDAux lost R3 at seg10+$%04X after round-trip" % off)

        omf = os.path.join(td, "wind.omf")
        back_s = os.path.join(td, "wind.s")
        back = os.path.join(td, "wind.back.omf")
        r = run([args.asmiigs, wind, "-o", omf] + inc + ["-I", os.path.dirname(wind)])
        if r.returncode:
            print("FAIL: assemble NewCalls\n" + (r.stderr or r.stdout)[-800:])
            return 1
        a = omf_sites.reloc_sites(args.dumpiigs, omf)
        site = a.get((13, wind_off))
        # Ledger ASM-66: `pea Label+$80000000>>16` is the bank word of
        # Label with the flag bit: a shift=-16 record of the full target.  It
        # used to be a shift-0 record (packed into a SUPER), which relocated
        # the pushed word as an address -- this check demanded that record.
        if not site or site[0] != "R" or site[1] != 2 or site[2] != -16:
            print("FAIL: original WindMgr missing R2 shift -16 at seg13+$%04X: %r"
                  % (wind_off, site))
            return 1
        r = run([args.deasmiigs, omf, "-o", back_s])
        if r.returncode:
            print("FAIL: deasmiigs NewCalls refused\n" + (r.stderr or r.stdout)[-800:])
            return 1
        text = open(back_s, encoding="latin-1", errors="replace").read()
        # The HandleDiskInsert pair must not be a bare pea $8000 before the
        # following named pea.
        if not re.search(r"\bpea\s+\w+\+\$80000000>>16\b", text, re.I):
            fails.append("WindMgr missing pea Label+$80000000>>16 spelling")
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode:
            fails.append("WindMgr reassembly failed")
        else:
            b = omf_sites.reloc_sites(args.dumpiigs, back)
            if (13, wind_off) not in b or b[(13, wind_off)][:3] != site[:3]:
                fails.append(
                    "WindMgr lost R2 shift -16 at seg13+$%04X after round-trip: %r"
                    % (wind_off, b.get((13, wind_off)))
                )

    if fails:
        print("FAIL:")
        for f in fails:
            print("  -", f)
        return 1
    print(
        "PASS: QDAux R3 mid-DB ADR + WindMgr pea Label+$80000000>>16 recover SUPER"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
