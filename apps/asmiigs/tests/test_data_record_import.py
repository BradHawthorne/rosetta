#!/usr/bin/env python3
"""A data record's label satisfies an IMPORT an earlier PROC made of it.

Ledger ASM-72, found through MSDos.aii.  `system_call PROC` imports
`max_sys,sys_tbl`; the `dispatch_tables Record` after it defines
`Entry sys_tbl`, `sys_tbl DC.W ...` and `max_sys equ *-sys_tbl`.  The record's
labels are defined twice, as `dispatch_tables.sys_tbl` and as the bare name,
and the bare spelling was skipped whenever a symbol of that name already
existed.  An IMPORT is such a symbol, so the bare name stayed an import of
value 0: `max_sys` assembled as the record's offset in the file ($7C) where
the table is 8 bytes, and both FST dispatch bounds (`cpx #max_call+1`,
`cpx #max_sys+1`) accepted call numbers past the end of their tables.

A PROC that defines an imported name already satisfies the import (the
symbol table replaces an external with the definition); a record's label now
does the same.  The image is linked and read back in the simulator at two
load addresses.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import tempfile

SRC = """         MACHINE M65816
         LONGA ON
         LONGI ON
A        PROC
         IMPORT MAXC,TBL,MAXS,STB
         stp
F1       dc.w  MAXC
F2       dc.w  MAXS
F3       cpx   #MAXC+1
F4       dc.l  TBL
F5       dc.l  STB
         ENDP
B        PROC
         ds    $E
         ENDP
DT       Record
         ENTRY TBL
TBL      dc.w  1,2,3
ENDT
         EXPORT MAXC:EQU
MAXC     equ   ENDT-TBL
         ENTRY STB
STB      dc.w  7,8
         EXPORT MAXS:EQU
MAXS     equ   *-STB
         ENDR
         END
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120)


def read16(sim, image, load, addrs):
    r = run([sim, image, "%X" % load] + ["%X:16=0" % a for a in addrs])
    got = re.findall(r"\$([0-9A-F]+):16\s+expect \$[0-9A-F]+\s+got \$([0-9A-F]+)",
                     r.stdout + r.stderr)
    if len(got) != len(addrs):
        raise RuntimeError("sim_runner gave %d of %d reads\n%s" %
                           (len(got), len(addrs), r.stdout + r.stderr))
    return [int(v, 16) for _a, v in got]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--sim", required=True)
    args = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory(prefix="rosetta-asm72-") as td:
        src = os.path.join(td, "dr.s")
        with open(src, "w", newline="\n") as fh:
            fh.write(SRC)
        obj = os.path.join(td, "dr.o")
        r = run([args.asmiigs, src, "-o", obj])
        if r.returncode != 0:
            print("FAIL: assembly\n" + r.stdout + r.stderr)
            return 1
        image = os.path.join(td, "dr.lnk")
        r = run([args.linkiigs, obj, "-o", image])
        if r.returncode != 0:
            print("FAIL: link\n" + r.stdout + r.stderr)
            return 1
        # A: stp(0) F1(1) F2(3) F3 cpx(5, operand 6) F4(8) F5(12); B: 16..29;
        # DT: TBL at 30, STB at 36.
        for load in (0x2000, 0x13456):
            try:
                v = read16(args.sim, image, load,
                           [load + o for o in (1, 3, 6, 8, 10, 12, 14, 30, 36)])
            except RuntimeError as e:
                fails.append(str(e))
                continue
            f1, f2, f3, t_lo, t_hi, s_lo, s_hi, tbl0, stb0 = v
            tbl = t_lo | (t_hi << 16)
            stb = s_lo | (s_hi << 16)
            want = [("MAXC = ENDT-TBL", f1, 6), ("MAXS = *-STB", f2, 4),
                    ("cpx #MAXC+1", f3, 7),
                    ("dc.l TBL is the record's table", tbl, load + 30),
                    ("dc.l STB is the record's table", stb, load + 36),
                    ("TBL's first word", tbl0, 1), ("STB's first word", stb0, 7)]
            for what, got, exp in want:
                if got != exp:
                    fails.append("%s at $%05X: got $%X, want $%X" % (what, load, got, exp))
    for f in fails:
        print("FAIL: " + f)
    if fails:
        return 1
    print("PASS: a data record's labels satisfy an earlier PROC's IMPORT at two load addresses")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
