#!/usr/bin/env python3
"""pea Label-1 and Label-1<<8 must keep R2 cRELOC. Ledger DSM-33 R2 ABS:pea.

`pea FWRET-1` (Misc Tools FwEntry/MonEntry) and `pea AnRTL-1<<8`
(Tool Locator Dispatch) historically emitted literals (`pea !$008C`,
`pea $7500`) when the -1 byte was landable-but-unnamed or the <<8
rotate left the value outside the segment.  Fail-before: literal
operand and missing size=2 cRELOC.  Pass-after: Label-1 / Label-1<<8
spelling and round-tripped cRELOC.

Ledger DSM-124: the fixture's `pea AnRTL-1<<8` follows a `bra` and nothing
reaches it; gap recovery no longer decodes it (a `bra` does not fall
through), and its field is the data spelling `DW anchor+$delta<<8`
(DSM-123), which counts as relocatable: the cRELOC check is unchanged.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         pea retlab-1
         lda $C015
         jmp elsewhere
retlab   nop
         rtl
elsewhere nop
         bra AnRTL
         pea AnRTL-1<<8
         nop
AnRTL    rtl
         ENDP
"""

RELOC_RE = re.compile(
    r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)\s+val=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r'^  segment (\d+) .*name="([^"]*)"')


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=180, errors="replace"
    )


def size2_crelocs(dumpiigs, path, segname="SEGA"):
    out, cur = [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            continue
        if cur != segname:
            continue
        m = RELOC_RE.search(line)
        # Ledger ASM-66: `pea AnRTL-1<<8` is a shift=+8 record of AnRTL-1,
        # no longer a shift-0 record of the rotated value, so the shift is
        # part of what must round-trip.
        if m and int(m.group(1)) == 2:
            out.append((int(m.group(3), 16), int(m.group(2)), int(m.group(4), 16)))
    return sorted(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "r2pea.s")
        omf = os.path.join(td, "r2pea.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ra = size2_crelocs(args.dumpiigs, omf)
        if len(ra) < 2:
            print("FAIL: fixture needs two size=2 cRELOCs, got %r" % (ra,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()

        good_reloc_pea = re.findall(
            r"^\s*(?:[A-Za-z_][\w]*\s+)?"
            r"pea\s+!?(?:"
            r"[A-Za-z_][\w]*\s*-\s*1(?:\s*<<\s*8)?"
            r"|[A-Za-z_][\w]*\s*\+\s*\$?[0-9A-Fa-f]+(?:\s*(?:<<|>>)\s*8)?"
            r"|[A-Za-z_][\w]*"
            r")\s*(?:;.*)?$",
            text,
            re.M | re.I,
        )
        # DSM-124: an unreached `pea` left as data, its field `DW X<<8`.
        good_reloc_pea += re.findall(
            r"^\s*DB\s+\$F4\s*\n\s*DW\s+[A-Za-z_]\w*(?:\s*[-+]\s*\$?[0-9A-Fa-f]+)?"
            r"\s*(?:<<|>>)\s*8\s*(?:;.*)?$",
            text,
            re.M | re.I,
        )
        lit = re.findall(
            r"^\s*(?:[A-Za-z_][\w]*\s+)?pea\s+!?\$[0-9A-Fa-f]+\s*(?:;.*)?$",
            text,
            re.M | re.I,
        )
        if lit:
            fails.append("literal pea still present: %r" % (lit,))
        if len(good_reloc_pea) < 2:
            fails.append(
                "expected >=2 relocatable pea forms; got %r"
                % (good_reloc_pea,)
            )

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: reassembly failed\n" + r.stdout + r.stderr)
            print("--- emitted ---")
            for line in text.splitlines():
                if line.strip() and not line.lstrip().startswith(";"):
                    print("   ", line.rstrip())
            return 1
        rb = size2_crelocs(args.dumpiigs, rt)
        if ra != rb:
            fails.append(
                "size=2 cRELOC did not round-trip\n    orig %r\n    back %r"
                % (ra, rb)
            )

    if fails:
        print("--- emitted ---")
        for line in text.splitlines():
            if line.strip() and not line.lstrip().startswith(";"):
                print("   ", line.rstrip())
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: R2 ABS pea Label-1 / Label-1<<8 keep cRELOC")
    return 0


if __name__ == "__main__":
    sys.exit(main())
