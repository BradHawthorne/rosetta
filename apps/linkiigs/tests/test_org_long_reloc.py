#!/usr/bin/env python3
"""A long operand in an ORG'd segment keeps its bank.  Ledger LNK-09.

A `$F7` SUPER record carries no value: the patch value has to be read back out
of the code data.  The linker read it and treated it as an INTRA-SEGMENT
OFFSET, then applied its replacement semantics `seg_addr + value`.  What is
actually stored there is the ABSOLUTE address the assembler resolved, and the
two differ by the segment's own ORG.

For a segment based at 0 they are the same number, which is why this survived:
every other link in this repository is ORG-0.  Apple's SERIAL firmware is
`ORG $FF0000`, and there the linker computed

    seg_addr + value = $FF0000 + $FF05DE = $1FE05DE  ->  truncates to $FE05DE

so `LDA >FFDEVLBL-$C1,x` addressed one whole BANK below its target.  Twenty-six
patch sites in that one image, silently, with the assembler's own listing
showing the correct `BF DE 05 FF`.

The test is built to fail on the pre-fix linker in the one way that matters --
the bank byte -- and it checks both directions:

  * an ORG'd segment's long operands must keep their bank through the link;
  * an ORG-0 segment must be completely unaffected, because that is the case
    the old code was accidentally right about and the fix must not disturb it.

Exit codes: 0 pass, 1 failure, 77 tools absent (CTest SKIP).
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
LINK = os.environ.get("LINKIIGS_BIN")

T = chr(9)
NL = chr(10)


def src(org):
    """A segment with several long self-references, so the assembler groups
    them into a SUPER record rather than individual cRELOCs."""
    lines = [T + T + "MACHINE 65816", T + T + "LONGA ON", T + T + "LONGI ON",
             "SEG" + T + T + "PROC"]
    if org is not None:
        lines.append(T + T + "ORG" + T + org)
    lines.append(T + T + "CLC")
    for _ in range(12):
        lines.append(T + T + "LDA" + T + ">TARGET,x")
    lines += [T + T + "RTL",
              "TARGET" + T + T + "DC.B" + T + "$5A,$A5,$5A,$A5",
              T + T + "ENDP", T + T + "END", ""]
    return NL.join(lines)


def main() -> int:
    if not (ASM and LINK) or not all(os.path.exists(p) for p in (ASM, LINK)):
        print("SKIP: asmiigs / linkiigs not present")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def build(name, org, base):
            p = os.path.join(td, name + ".s")
            o = os.path.join(td, name + ".omf")
            bn = os.path.join(td, name + ".bin")
            with open(p, "w", encoding="ascii", newline=NL) as fh:
                fh.write(src(org))
            r = subprocess.run([ASM, p, "-o", o], capture_output=True,
                               text=True, timeout=120)
            if r.returncode:
                return r, b""
            r = subprocess.run([LINK, "--format", "binary", "--base", base,
                                "-o", bn, o], capture_output=True, text=True,
                               timeout=120)
            data = open(bn, "rb").read() if os.path.exists(bn) else b""
            return r, data

        # --- the ORG'd case: this is what regressed ---------------------------
        r, img = build("orgd", "$FF0000", "0xFF0000")
        check("an ORG $FF0000 segment assembles and links",
              r.returncode == 0 and len(img) > 0,
              (r.stderr or r.stdout).strip()[-160:])

        # Every `LDA >TARGET,x` is `BF lo hi bank`.  TARGET is in bank $FF, so
        # every bank byte must be $FF.  Pre-fix they were $FE.
        longs = [i for i in range(len(img) - 3) if img[i] == 0xBF]
        banks = [img[i + 3] for i in longs]
        check("  it emitted the long-indexed loads", len(longs) == 12,
              "found %d" % len(longs))
        check("  every long operand keeps bank $FF (was $FE)",
              banks and all(b == 0xFF for b in banks),
              "banks: %s" % sorted(set("$%02X" % b for b in banks)))

        # ...and the address itself must point at TARGET, not one bank below.
        addrs = set(img[i + 1] | (img[i + 2] << 8) | (img[i + 3] << 16)
                    for i in longs)
        check("  ...and resolves inside bank $FF",
              addrs and all(0xFF0000 <= a <= 0xFFFFFF for a in addrs),
              sorted("$%06X" % a for a in addrs))

        # --- the control: ORG 0 must not move --------------------------------
        # The old code was accidentally correct here (org == 0, so the bias it
        # failed to subtract was zero).  A fix that changed this would be
        # trading one defect for another.
        r0, img0 = build("org0", None, "0x0000")
        check("an ORG-0 segment still links", r0.returncode == 0 and img0,
              (r0.stderr or r0.stdout).strip()[-160:])
        longs0 = [i for i in range(len(img0) - 3) if img0[i] == 0xBF]
        banks0 = [img0[i + 3] for i in longs0]
        check("  ...with bank $00 throughout, unchanged by the fix",
              banks0 and all(b == 0x00 for b in banks0),
              "banks: %s" % sorted(set("$%02X" % b for b in banks0)))

    print()
    if failures:
        print("FAIL: org_long_reloc - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: org_long_reloc - long operands keep their bank through a link "
          "of an ORG'd segment, and ORG-0 is untouched")
    return 0


if __name__ == "__main__":
    sys.exit(main())
