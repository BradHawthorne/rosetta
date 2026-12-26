#!/usr/bin/env python3
"""ORCA/APW: an EQU inside a segment is that segment's label only.  Ledger ASM-226.

Asm65816 2.1.0 FPas1 P3-P4: "GEQU is the only true global label"; every other
label goes to the local symbol table, which SENDP discards at the segment's
END, and SLCHK searches the local table, then the global one.  A name the
segment cannot see is an external that the linker resolves (ORCA/M 2.0
pp. 304, 483).  asmiigs gave an EQU a bare spelling every later (and earlier)
segment could bind, so Asm65816's own SFINI `LDX SYM` (COMMON's SYM, through
USING) bound FAsmb's `SYM EQU R0` and assembled as A6 00 where the shipped
binary has AE DA 0D.  That fallback came from e0eba36 and is removed for
ORCA/APW files; MPW PROC files keep it.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

BASE = 0x2000
COMMON = "COMMON   DATA\nSYM      DC    I1'0'\n         END\n"
CASES = {
    # SFINI reaches COMMON's SYM through USING; SPRSYM's EQU 0 is its own.
    "using_after": COMMON + ("SFINI    START\n         USING COMMON\n         LDX   SYM\n         RTS\n"
                             "         END\nSPRSYM   START\nSYM      EQU   0\n         LDA   SYM\n"
                             "         RTS\n         END\n"),
    "using_before": COMMON + ("SPRSYM   START\nSYM      EQU   0\n         LDA   SYM\n         RTS\n"
                              "         END\nSFINI    START\n         USING COMMON\n         LDX   SYM\n"
                              "         RTS\n         END\n"),
    # an EQU of another segment is not visible: the name is an external
    "other_seg": ("SFINI    START\n         LDX   SYM2\n         RTS\n         END\n"
                  "SPRSYM   START\nSYM2     EQU   0\n         RTS\n         END\n"),
    # each segment its own value
    "two_values": ("SPRSYM   START\nLEN      EQU   5\n         LDA   #LEN\n         RTS\n         END\n"
                   "SFINI    START\nLEN      EQU   7\n         LDA   #LEN\n         RTS\n         END\n"),
    # a data area's EQU, reached through USING, is resolved by the linker (LNK-72)
    "data_equ": ("COMMON   DATA\nXC       EQU   5\nSYM      DC    I1'0'\n         END\n"
                 "SFINI    START\n         USING COMMON\nXL       EQU   7\n         LDA   #XC\n"
                 "         LDA   #XL\n         RTS\n         END\n"),
    # a GEQU is global
    "gequ": ("SFINI    START\n         LDA   #G\n         RTS\n         END\n"
             "G        GEQU  9\n"),
}


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        fails += not ok
        print("%s  %s%s" % ("PASS" if ok else "FAIL", what, "" if ok else ": " + detail))

    with tempfile.TemporaryDirectory() as tmp:
        for case, src in CASES.items():
            s, o, b = (os.path.join(tmp, case + x) for x in (".asm", ".omf", ".bin"))
            with open(s, "w", newline="\n") as f:
                f.write(src)
            r = run([a.asmiigs, "--dialect-orca", s, "-o", o])
            if r.returncode != 0:
                check(False, case + ": assemble", (r.stdout + r.stderr).strip()[:300])
                continue
            r = run([a.linkiigs, o, "--format", "binary", "--base", hex(BASE), "-o", b])
            msg = (r.stdout + r.stderr).strip()
            if case == "other_seg":
                check(r.returncode != 0 and "SYM2" in msg,
                      "other_seg: another segment's EQU is not seen (unresolved SYM2)", msg[:300])
                continue
            if r.returncode != 0:
                check(False, case + ": link", msg[:300])
                continue
            bb = open(b, "rb").read()
            if case in ("using_after", "using_before"):
                i = bb.find(b"\xae")
                ok = i >= 0 and (bb[i + 1] | bb[i + 2] << 8) == BASE   # COMMON is first
                check(ok, case + ": LDX SYM is COMMON's SYM (AE, absolute), not EQU 0 (A6 00)", bb[:24].hex())
                j = bb.find(b"\xa5\x00")
                check(j >= 0, case + ": SPRSYM's own LDA SYM uses its EQU 0", bb[:24].hex())
            if case == "two_values":
                check(b"\xa9\x05\x00" in bb and b"\xa9\x07\x00" in bb,
                      "two_values: LEN is 5 in SPRSYM and 7 in SFINI", bb.hex())
            if case == "data_equ":
                check(b"\xa9\x05\x00\xa9\x07\x00" in bb, "data_equ: #XC via USING is 5, own #XL is 7", bb.hex())
            if case == "gequ":
                check(bb[:3] == b"\xa9\x09\x00", "gequ: a GEQU is seen everywhere", bb.hex())
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())