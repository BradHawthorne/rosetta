#!/usr/bin/env python3
"""`ADR` must relocate its 3-byte address field.  Ledger ASM-56.

`ADR` (DIR_DL) emitted its three bytes and **no relocation record**, so a 3-byte
pointer field kept its segment-relative value and was never fixed up at link
time.  Its siblings all relocate: `ADRL`/`DC.L` (DIR_DL4) and `DC.W` (DIR_DW)
both emit one for a lone relocatable symbol.  `ADR` was the single address
directive that silently did not -- exit 0, and a field that reads as a plausible
low address.

This was already **known and worked around rather than fixed**.  The
DIR_DW/DIR_DA comment in `dir_data.c` records the consequence in its own words --
*"the no-reloc ADR/DIR_DL path drops it -> $00139A not $00E39A"* -- and
`ROSETTA_DC_A_ADDR` exists to route `DC.A` onto a different path because of it.

It survived because the GS/OS source tree contains **zero** `ADR` uses (131
`DC.A`, 3 `DA`, all of which route to DIR_DW), so no corpus hash and no byte-diff
reference could ever move.  A directive nothing in the oracle exercises is
exactly where a defect lives undisturbed -- which is why this fixture exists
rather than a corpus number.

What is asserted, and why each part:

  * the intra-segment case emits `cRELOC size=3` -- the defect proper;
  * the intersegment case, via `&SEGREF`, emits `cINTERSEG size=3` -- this is
    what lets a decompile reproduce a 3-byte relocation in DATA (DSM-51);
  * **the emitted BYTES are unchanged**.  The fix is purely additive: it adds
    records, it does not move data.  A byte change here would mean it had done
    something else as well;
  * a CONSTANT operand still does not relocate.  Relocating everything would be
    the opposite defect and just as silent;
  * `ADRL` and `DC.W` still relocate, so the mirrored branch did not disturb the
    paths it was copied from.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
SEGA     PROC
         DB    $11,$22,$33,$44,$55
lbl      DB    $77
         ADR   lbl
         ADRL  lbl
         DW    lbl
         ADR   $123456
         ADR   &SEGREF(SEGB,$0004)
         ENDP
SEGB     PROC
         DB    $11,$22,$33,$44
tgt      DB    $AA,$BB
         ENDP
"""

# The data ADR/ADRL/DW/ADR-const/ADR-segref produce, unchanged by the fix.
EXPECTED_SEGA = "112233445577" "050000" "05000000" "0500" "563412" "040000"

RELOC_RE = re.compile(r"cRELOC\s+size=(\d+)\s+shift=-?\d+\s+off=\$([0-9A-Fa-f]+)")
INTER_RE = re.compile(r"cINTERSEG\s+size=(\d+)\s+shift=-?\d+\s+off=\$([0-9A-Fa-f]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "adr.s")
        o = os.path.join(td, "adr.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", o])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1

        segs = segment_code(o)
        sega = next((d for n, d in segs if n == "SEGA"), None) if segs else None
        if sega is None:
            print("FAIL: SEGA not found in the object")
            return 1
        if sega.hex() != EXPECTED_SEGA:
            fails.append("SEGA's bytes changed.  ASM-56 adds relocation RECORDS "
                         "and must not move data.\n    expected %s\n    got      %s"
                         % (EXPECTED_SEGA, sega.hex()))

        dump = run([args.dumpiigs, o]).stdout
        relocs = [(int(a), int(b, 16)) for a, b in RELOC_RE.findall(dump)]
        inters = [(int(a), int(b, 16)) for a, b in INTER_RE.findall(dump)]

        # ADR lbl sits at offset 6; ADRL at 9; DW at 13; the constant at 15;
        # the &SEGREF at 18.
        if (3, 0x06) not in relocs:
            fails.append("`ADR lbl` emitted no `cRELOC size=3` at offset $06 -- "
                         "the 3-byte address field is not relocated and keeps a "
                         "segment-relative value (ASM-56).  relocs: %r" % relocs)
        if (4, 0x09) not in relocs:
            fails.append("`ADRL lbl` lost its relocation; the mirrored branch "
                         "disturbed the path it was copied from.  relocs: %r"
                         % relocs)
        if (2, 0x0D) not in relocs:
            fails.append("`DW lbl` lost its relocation.  relocs: %r" % relocs)
        if any(off == 0x0F for _, off in relocs + inters):
            fails.append("`ADR $123456` acquired a relocation.  A constant is not "
                         "an address, and relocating one is the same defect facing "
                         "the other way.  relocs: %r inters: %r" % (relocs, inters))
        if (3, 0x12) not in inters:
            fails.append("`ADR &SEGREF(SEGB,$0004)` emitted no `cINTERSEG size=3` "
                         "at offset $12.  Without it a decompile cannot reproduce "
                         "a 3-byte relocation in data at all (DSM-51).  "
                         "inters: %r" % inters)

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: ADR relocates intra- and inter-segment, leaves constants alone, "
          "and moves no bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
