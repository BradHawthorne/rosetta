#!/usr/bin/env python3
"""An ORCA/APW object's expression records carry Asm65816's opcode.  Ledger ASM-220.

Asm65816 2.1.0 (FSntx EV5D-EV5F, FKeep SKEXP) chooses the record per reference:
an instruction operand of 2-3 bytes that uses a label from outside the segment
is BKEXPR ($ED), of 1 byte ZEXPR ($EC); a label of the segment itself, or a
forced mode (`<` `|` `>`, and every PEA), is EXPR ($EB); JSL is LEXPR ($F3);
DC is EXPR.  DATACHK OFF / CODECHK OFF map BKEXPR to EXPR for data- / code-bank
instructions; DYNCHK OFF maps EXPR and BKEXPR to LEXPR.  asmiigs wrote $EB for
all of them; Apple's APW objects of BusyBox have 37 $ED.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

HEAD = ("seg2     start\n         rts\nother    entry\n         dc    i2'5'\n         end\n"
        "seg1     start\n         using x\nlab      dc    i2'1'\n")
TAIL = "         rts\n         end\n"
# (source lines after lab, expected opcodes of seg1's expression records in order)
CASES = [
    ("own label: lda lab", "         lda   lab\n", [0xEB]),
    ("other segment: lda other", "         lda   other\n", [0xED]),
    ("import, dp indirect: lda [ext],y", "         lda   [ext],y\n", [0xEC]),
    ("forced: lda <ext / lda |other / lda >other",
     "         lda   <ext\n         lda   |other\n         lda   >other\n", [0xEB, 0xEB, 0xEB]),
    ("pea other (PEA is forced)", "         pea   other\n", [0xEB]),
    ("jsl other", "         jsl   other\n", [0xF3]),
    ("jmp other", "         jmp   other\n", [0xED]),
    ("immediate: lda #other", "         lda   #other\n", [0xED]),
    ("dc a'other'", "         dc    a'other'\n", [0xEB]),
    ("datachk off: lda other -> EXPR, jmp other stays",
     "         lda   other\n         datachk off\n         lda   other\n         jmp   other\n",
     [0xED, 0xEB, 0xED]),
    ("codechk off: jmp other -> EXPR, lda other stays",
     "         codechk off\n         jmp   other\n         lda   other\n", [0xEB, 0xED]),
    ("dynchk off: own, other, dc -> LEXPR; ZEXPR stays",
     "         dynchk off\n         lda   lab\n         lda   other\n         dc    a'other'\n"
     "         lda   [ext],y\n", [0xF3, 0xF3, 0xF3, 0xEC]),
    ("dynchk on again", "         dynchk off\n         dynchk on\n         lda   other\n", [0xED]),
]


def expr_ops(path):
    """{segment name: [expression record opcodes]} for an OMF v2 object."""
    d = open(path, "rb").read()
    out, off = {}, 0
    while off + 48 <= len(d):
        bc, = struct.unpack_from("<I", d, off)
        if bc == 0:
            break
        b = d[off:off + bc]
        dn, dd = struct.unpack_from("<HH", b, 0x28)
        n = b[dn + 10]
        name = b[dn + 11:dn + 11 + n].decode("latin1")
        ops, p = [], dd
        while p < bc:
            op = b[p]
            p += 1
            if op == 0x00:
                break
            if op <= 0xDF:
                p += op
            elif op == 0xF2:
                k, = struct.unpack_from("<I", b, p)
                p += 4 + k
            elif op == 0xF1:
                p += 4
            elif op == 0xE6:
                p += 1 + b[p] + 4
            elif op == 0xE4:   # USING: name only (ASM-227, Asm65816 SKDAT)
                p += 1 + b[p]
            elif op in (0xEB, 0xEC, 0xED, 0xF3):
                ops.append(op)
                q = p + 1
                while b[q] != 0:
                    t = b[q]
                    if t in (0x81, 0x87):
                        q += 5
                    elif t in (0x82, 0x83, 0x84, 0x85, 0x86):
                        q += 2 + b[q + 1]
                    else:
                        q += 1
                p = q + 1
            else:
                ops.append(("other", op))
                break
        out[name] = ops
        off += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0
    with tempfile.TemporaryDirectory() as tmp:
        src, omf = os.path.join(tmp, "t.asm"), os.path.join(tmp, "t.omf")
        for what, body, want in CASES:
            if os.path.exists(omf):
                os.remove(omf)
            with open(src, "w", newline="\n") as f:
                f.write(HEAD + body + TAIL)
            r = subprocess.run([a.asmiigs, "--dialect-orca", src, "-o", omf],
                               capture_output=True, text=True, errors="replace", timeout=60)
            got = expr_ops(omf).get("seg1") if r.returncode == 0 and os.path.exists(omf) else None
            ok = got == want
            fails += not ok
            print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": rc %d got %s want %s %s" % (
                r.returncode, None if got is None else ["$%02X" % x if isinstance(x, int) else x for x in got],
                ["$%02X" % x for x in want], (r.stdout + r.stderr).strip()[:200])))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())