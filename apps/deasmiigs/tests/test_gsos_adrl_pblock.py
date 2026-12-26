#!/usr/bin/env python3
"""GS/OS inline ADRL pBlock must keep size=4 reloc. Ledger DSM-33.

Primary `gsos.macros.src` expands `_XxxGS &params` to:
  jsl $E100A8
  DC.B lo,hi
  DC.L &params

deasmiigs's inline-call special case historically emitted
`ADRL $xxxxxxxx ; parameter block`, which reassembled with no cRELOC /
cINTERSEG.  Corpus impact: StdFile I4 pblocks, GetThePrefix R4 oldPrefs,
FontMgr / MediaCtlTool R4 ADRL abs, etc.

Fixture covers both shapes:
  SEGA: local cRELOC size=4 onto PBlock (R4)
  SEGB: cINTERSEG size=4 onto SEGA's PBlock (I4)

Fail-before: absolute ADRL hex and missing size=4 records.
Pass-after: ADRL (or DL) names a relocatable operand; size=4 records return.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """         MACHINE 65816
         LONGA ON
         LONGI ON
SEGA     PROC
         JSL   $E100A8
         DW    $200F
         ADRL  PBlock
         RTL
PBlock   DW    1
         DW    0
         ENDP
SEGB     PROC
         JSL   $E100A8
         DW    $202C
         ADRL  &SEGREF(SEGA,$0008)
         RTL
         ENDP
"""

RELOC_RE = re.compile(
    r"(cRELOC|cINTERSEG)\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r'^  segment (\d+) .*name="([^"]*)"')


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def size4_by_seg(dumpiigs, path):
    out = {}
    cur = None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            out.setdefault(cur, [])
            continue
        if cur is None:
            continue
        m = RELOC_RE.search(line)
        if m and int(m.group(2)) == 4 and int(m.group(3)) == 0:
            out[cur].append((m.group(1), int(m.group(4), 16)))
    return {k: sorted(v) for k, v in out.items()}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "gsos_adrl.s")
        omf = os.path.join(td, "gsos_adrl.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ra = size4_by_seg(args.dumpiigs, omf)
        if not ra.get("SEGA") or not any(k == "cRELOC" for k, _ in ra["SEGA"]):
            print("FAIL: fixture SEGA needs a size=4 cRELOC, got %r" % (ra,))
            return 1
        if not ra.get("SEGB") or not any(k == "cINTERSEG" for k, _ in ra["SEGB"]):
            print("FAIL: fixture SEGB needs a size=4 cINTERSEG, got %r" % (ra,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        # Must not emit absolute hex ADRL for the relocated pBlock fields.
        abs_adrl = re.findall(
            r"^\s+ADRL\s+\$[0-9A-Fa-f]+\s*;\s*parameter block\s*$",
            text, re.M)
        if abs_adrl:
            fails.append("still emitting absolute ADRL pBlock: %r" % (abs_adrl,))
        # Must spell a relocatable operand (label, label-1, or &SEGREF / ^&SEGREF).
        named = re.findall(
            r"^\s+(?:ADRL|DL)\s+(\S+)\s*;\s*parameter block\s*$",
            text, re.M)
        if len(named) < 2:
            # Some paths may drop the comment; accept ADRL/DL of non-hex near JSL inline.
            named = re.findall(
                r"^\s+(?:ADRL|DL)\s+(\S+)\s*(?:;.*)?$",
                text, re.M)
            named = [n for n in named if not re.match(r"^\$[0-9A-Fa-f]+$", n)]
        if len(named) < 2:
            fails.append("expected >=2 named ADRL/DL pBlock operands, got %r" % (named,))
        else:
            for n in named[:2]:
                if re.match(r"^\$[0-9A-Fa-f]+$", n):
                    fails.append("pBlock operand still absolute: %s" % n)
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: reassembly failed\n" + r.stdout + r.stderr)
            print("--- emitted ---")
            for line in text.splitlines():
                if line.strip() and not line.lstrip().startswith(";"):
                    print("   ", line.rstrip())
            return 1
        rb = size4_by_seg(args.dumpiigs, rt)
        for seg in ("SEGA", "SEGB"):
            if ra.get(seg) != rb.get(seg):
                fails.append(
                    "size=4 records did not round-trip on %s\n    orig %r\n    back %r"
                    % (seg, ra.get(seg), rb.get(seg)))

    if fails:
        print("--- emitted ---")
        for line in text.splitlines():
            if line.strip() and not line.lstrip().startswith(";"):
                print("   ", line.rstrip())
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: GS/OS inline ADRL pBlock keeps R4/I4 size=4 relocs")
    return 0


if __name__ == "__main__":
    sys.exit(main())
