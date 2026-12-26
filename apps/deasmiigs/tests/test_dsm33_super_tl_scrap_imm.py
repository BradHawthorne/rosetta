#!/usr/bin/env python3
"""tl_startstop / Scrap SUPER IMM address + local End-Start[-N].

DSM-33 SUPER residual (2026-09-06 CT), updated for ASM-SYMDIFF-ABS (f2fc6a1):

1. tl_startstop seg1+$0048 R2* -- `lda #addPages` is a LABEL address, so it is
   still a relocation. It must survive the round trip as a SUPER R2.

2. A DIFFERENCE of two labels is an absolute constant, not an address:
   tl_startstop seg1+$016E `cmp #endTools-toolTable` ($002D),
   Scrap_scrap seg20+$02EB `ldx #displayTableEnd-displayTable-4` ($000C) and
   seg20+$0872 `cmp #actionEnd-actionTable` ($0014).
   This test used to demand an R2 on these three immediates.  That premise was
   wrong: asmiigs gave them a relocation, so the linker added the load address
   to a length.  Measured on Apple's shipped GS/OS 6.0.1 `SYSTEM/TOOLS/TOOL022`
   (Scrap; disk image 1): `ldx #$000C` at main+$088F and `cmp #$0014` at
   main+$0E1A carry NO relocation, while the table-address operands next to
   them (`lda displayTable,x`, `jmp (actionTable,x)`) are SUPER R2 at +4 / +5.
   Rosetta now matches: the immediates have no record, the neighbouring
   address operands keep theirs (seg20+$02EF, +$02F2, +$087B).

Fail-before: the original object carried an R2 on the End-Start immediates.
Pass-after: it carries none, the decompile+reassembly adds none, the immediate
values survive byte for byte, and every real address operand keeps its record.
Non-SUPER must stay 0 on these modules.

Offsets re-measured 2026-10-25: scrap.asm's PushLong >scrapHandle loads its operand
(lda >x = 4 bytes) again since the macro-emptiness fix (IF &addr<NE>'' THEN lda).  The
previous offsets (0x2E7/0x2EB/0x2EE/0x872/0x877) were calibrated to the output that had
lost that lda (00cf3e4..), i.e. to a defect; every site is exactly 4 bytes later.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

sys.path.insert(
    0,
    os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts"
    ),
)
import corpus_roundtrip  # noqa: E402
import omf_sites  # noqa: E402


# Sites this test knows are still lost, each with its cause.  The test fails if
# one stops being lost, so the entry cannot go stale.
KNOWN_OPEN = {
    # (empty)  tl_startstop seg1+$011C -- a cross-segment BRL in front of a
    # tag/pointer table, once decoded as data -- is recovered now
    # (deasmiigs_brl_interseg_table).  An entry here must name a site that is
    # still lost.
}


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
    tl = os.path.join(GT, "tl", "startstop.asm")
    scrap = os.path.join(GT, "Scrap", "scrap.asm")
    for p, label in ((tl, "startstop.asm"), (scrap, "scrap.asm")):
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

    cases = [
        # (name, source, segment, address-operand offsets that stay SUPER R2,
        #  End-Start immediate operand offsets that carry NO relocation)
        # +1 since GSOS61-32: startstop.asm:414 `jsr Stack_Entry` ($E100B0)
        # is now the 4-byte JSL MPW emits, at seg1+$29 -- same operands.
        ("tl_startstop", tl, 1, (0x48,), (0x16E,)),
        ("Scrap_scrap", scrap, 20, (0x2F8, 0x2FB, 0x884), (0x2F4, 0x87F)),  # +9 since ASM-85
    ]
    fails = []

    with tempfile.TemporaryDirectory() as td:
        for name, src, seg, offs, absoffs in cases:
            omf = os.path.join(td, name + ".omf")
            back_s = os.path.join(td, name + ".s")
            back = os.path.join(td, name + ".back.omf")
            r = run([args.asmiigs, src, "-o", omf] + inc + ["-I", os.path.dirname(src)])
            if r.returncode:
                print("FAIL: assemble %s\n%s" % (name, (r.stderr or r.stdout)[-800:]))
                return 1
            a = omf_sites.reloc_sites(args.dumpiigs, omf)
            for off in offs:
                site = a.get((seg, off))
                if not site or site[0] != "R" or site[1] != 2 or not site[3]:
                    print(
                        "FAIL: original %s missing SUPER R2 at seg%d+$%04X"
                        % (name, seg, off)
                    )
                    return 1
            for off in absoffs:
                if (seg, off) in a:
                    print(
                        "FAIL: original %s relocates the End-Start immediate at "
                        "seg%d+$%04X (a label difference is absolute; Apple's "
                        "shipped TOOL022 has no record there)" % (name, seg, off)
                    )
                    return 1
            code_a = corpus_roundtrip.segment_code(omf)[seg][1]
            r = run([args.deasmiigs, omf, "-o", back_s])
            if r.returncode:
                fails.append("%s deasmiigs refused" % name)
                continue
            r = run([args.asmiigs, back_s, "-o", back] + inc)
            if r.returncode:
                fails.append("%s reassembly failed" % name)
                continue
            b = omf_sites.reloc_sites(args.dumpiigs, back)
            correct, missing, added, wrong = omf_sites.compare(a, b)
            super_miss = [k for k in missing if a[k][3]]
            nonsuper = [k for k in missing if not a[k][3]
                        and (name, k) not in KNOWN_OPEN]
            for key, why in KNOWN_OPEN.items():
                if key[0] == name and key[1] not in missing:
                    fails.append("%s: %s is fixed now -- delete it from KNOWN_OPEN"
                                 % (name, key))
            if nonsuper:
                fails.append("%s non-SUPER missing %s" % (name, nonsuper))
            for off in offs:
                if (seg, off) not in b:
                    fails.append(
                        "%s lost SUPER R2 at seg%d+$%04X after RT" % (name, seg, off)
                    )
            code_b = corpus_roundtrip.segment_code(back)[seg][1]
            for off in absoffs:
                if (seg, off) in b:
                    fails.append(
                        "%s RT invented a relocation on the End-Start immediate "
                        "at seg%d+$%04X" % (name, seg, off)
                    )
                if code_a[off:off + 2] != code_b[off:off + 2]:
                    fails.append(
                        "%s End-Start immediate at seg%d+$%04X changed value: "
                        "%s -> %s" % (name, seg, off, code_a[off:off + 2].hex(),
                                      code_b[off:off + 2].hex())
                    )
            if added:
                fails.append("%s RT added relocations: %s" % (name, sorted(added)))
            print(
                "%s correct=%d miss=%d SUPER_miss=%d nonSUPER=%d"
                % (name, len(correct), len(missing), len(super_miss), len(nonsuper))
            )

    if fails:
        print("FAIL:")
        for f in fails:
            print(" ", f)
        return 1
    print("PASS: tl_startstop + Scrap_scrap address SUPER R2 sites kept; End-Start "
          "immediates absolute (no relocation, value kept); non-SUPER 0")
    return 0


if __name__ == "__main__":
    sys.exit(main())
