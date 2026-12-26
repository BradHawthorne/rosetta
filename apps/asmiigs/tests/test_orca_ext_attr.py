#!/usr/bin/env python3
"""ORCA L: and T: of a label not in the segment go to the linker.  Ledger ASM-231.

Asm65816 2.1.0 FEval SATRB: for a label SLCHK finds in the segment, L: is its
length, C: is 1; for one it does not find (LB4), C: is the constant 0 and L:/T:
become an operand with TOK_ISP 3/4, which FKeep SKEXP2 (KP5-KP6) writes into the
expression record as $84 / $85 + the label's name.  ORCA Linker 2.2.0 exp.asm
AttrLength/AttrType read the symbol's length/type attribute.  asmiigs refused
`L:ext` as a tool_gap (ASM-204).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        n = [0]

        def assemble(text, orca=True):
            n[0] += 1
            src, obj = os.path.join(tmp, "t%d.asm" % n[0]), os.path.join(tmp, "t%d.obj" % n[0])
            with open(src, "w", newline="\n") as f:
                f.write(text)
            r = run([a.asmiigs] + (["--dialect-orca"] if orca else []) + [src, "-o", obj])
            d = open(obj, "rb").read() if r.returncode == 0 and os.path.exists(obj) else b""
            return r, d

        def out(r):
            return (r.stdout + r.stderr).strip()[:300]

        def c(v):
            return b"\x81" + v.to_bytes(4, "little")

        src = ("main     start\n"
               "lab      dc    i'L:ext'\n"
               "         dc    i'L:ext+1'\n"
               "         dc    i'2*L:ext'\n"
               "         dc    i'T:ext'\n"
               "         lda   #L:ext\n"
               "         dc    i'C:ext'\n"
               "         dc    i'L:lab'\n"
               "         rtl\n"
               "         end\n")
        r, d = assemble(src)
        check(r.returncode == 0, "L:/T: of a label not in the segment assemble", out(r))
        recs = [
            ("dc i'L:ext'", b"\xeb\x02\x84\x03ext\x00"),
            ("L:ext+1", b"\xeb\x02\x84\x03ext" + c(1) + b"\x01\x00"),
            ("2*L:ext", b"\xeb\x02" + c(2) + b"\x84\x03ext\x03\x00"),
            ("T:ext is $85", b"\xeb\x02\x85\x03ext\x00"),
            ("lda #L:ext", b"\xed\x02\x84\x03ext\x00"),
        ]
        pos = 0
        for what, rec in recs:
            i = d.find(rec, pos)
            check(i >= 0, "record, " + what, d.hex())
            if i >= 0:
                pos = i + len(rec)
        check(d.find(b"\x00\x00\x02\x00\x6b", pos) >= 0,
              "C:ext is 0 and L:lab (a 2-byte DC) is 2, both constants", d.hex())

        r, d = assemble("main     start\nlab      dc    i'T:lab'\n         rtl\n         end\n")
        check(r.returncode != 0 and "ASM-204" in out(r),
              "T: of a label of this segment is still the ASM-204 tool_gap",
              "rc %d %s" % (r.returncode, out(r)))

        r, d = assemble("main     start\n         lda   #L:ext\n         rtl\n         end\n", orca=False)
        check(r.returncode != 0 and ("ASM-229" in out(r) or "ASM-204" in out(r)),
              "non-ORCA output still refuses L: of an import", "rc %d %s" % (r.returncode, out(r)))
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())