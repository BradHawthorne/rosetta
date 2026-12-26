#!/usr/bin/env python3
"""SMC LONG ABS store to mid-instruction must keep R3 via >anchor+$delta. DSM-33.

Self-modifying `sta >mid` where mid sits inside another instruction is an
orphan target: historically deasmiigs emitted `Name EQU $xxxx` and
`sta >Name`.  asmiigs treats EQU as absolute, so the size=3 cRELOC is lost
on reassembly (ListMgr upcase helpers, desk CDAMenu, IW).

Forward EQU must not be used for these sites.  The use-site spelling is
`>anchor+$delta` where anchor is a landable label in the same segment.

Fail-before: orphan EQU name on the STA and missing size=3 cRELOC after RT.
Pass-after: STA operand is >anchor+$hex; size=3 cRELOC round-trips.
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
start    lda #$1234
         nop
         nop
         nop
         nop
         sta >start+1
         rtl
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


def size3_crelocs(dumpiigs, path, segname="SEGA"):
    out, cur = [], None
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(2)
            continue
        if cur != segname:
            continue
        m = RELOC_RE.search(line)
        if m and int(m.group(1)) == 3 and int(m.group(2)) == 0:
            out.append((int(m.group(3), 16), int(m.group(4), 16)))
    return sorted(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    text = ""
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "r3long.s")
        omf = os.path.join(td, "r3long.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture did not assemble\n" + r.stdout + r.stderr)
            return 1
        ra = size3_crelocs(args.dumpiigs, omf)
        if not ra:
            print("FAIL: fixture needs a size=3 cRELOC, got %r" % (ra,))
            return 1
        r = run([args.deasmiigs, omf, "-o", out])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused\n" + r.stdout + r.stderr)
            return 1
        text = open(out, encoding="utf-8", errors="replace").read()
        bad_sta = re.findall(
            r"^\s+sta\s+>([A-Za-z_][\w]*)\s*(?:;.*)?$", text, re.M | re.I
        )
        good_sta = re.findall(
            r"^\s+sta\s+>([A-Za-z_][\w]*)\s*\+\s*\$?[0-9A-Fa-f]+\s*(?:;.*)?$",
            text,
            re.M | re.I,
        )
        if not good_sta:
            fails.append(
                "expected sta >anchor+$delta; got bare names %r" % (bad_sta,)
            )
        else:
            for n in bad_sta:
                fails.append("sta still uses orphan EQU name: >%s" % n)

        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: reassembly failed\n" + r.stdout + r.stderr)
            print("--- emitted ---")
            for line in text.splitlines():
                if line.strip() and not line.lstrip().startswith(";"):
                    print("   ", line.rstrip())
            return 1
        rb = size3_crelocs(args.dumpiigs, rt)
        if ra != rb:
            fails.append(
                "size=3 cRELOC did not round-trip\n    orig %r\n    back %r"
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
    print("PASS: R3 LONG ABS sta uses >anchor+$delta and keeps cRELOC")
    return 0


if __name__ == "__main__":
    sys.exit(main())
