#!/usr/bin/env python3
"""R4 DL/DW adjacent-string recovery. Ledger DSM-33.

Entry-1 (DSM-91/54) treated any labelled instr_start at t+1 as `Proc-1`,
so SpeStr/Spe1str-style adjacent length bytes lost size=4 cRELOC
(`DW $008B` / orphan EQU). Gate Entry-1 on RTS/RTL at `t` (and NotImp-1
code shape). This gate uses LW dialogdata's four residual R4 sites when
the GS/OS corpus is present; otherwise a local adjacent-label fixture.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "..", "scripts"))

FIXTURE = """         MACHINE 65816
         LONGA ON
         LONGI ON
SEGA     PROC
         DC.L LabA
         DC.L LabB
LabA     DC.B $12
LabB     DC.B $0C
         DC.B 'Hi'
         ENDP
"""

# LW PrinterDrivers/dialogdata residual R4 sites (seg 1, 0-based)
# +1 since GSOS61-32 (a JSR to a long constant is the 4-byte JSL MPW emits, one byte
# earlier in the segment): was 02A8/02B0/02FE/038C.  Same four residual sites.
# 046b379 (a bare GOTO/AGO now skips the text it jumps over): `GOTO .suite` in LW
# dialogdata.asm skips the other-variant text, which held two of the four residual
# sites (0x02FF = the SPE1STR shape, 0x038D); the assembler no longer emits them.
# The two sites before the skipped text are unchanged.
# ASM-244 (19 Nov 2026): the strings are now assembled with ORCA argument grammar for ORCA's M16.Util
# stand-in (`--macro-args=orca:`, as the corpus harness does); before, each `str 'text'` was one byte and
# no text (an MPW-grammar expansion `C''text''`, now an Operand Syntax error).  The same two DC.L lines
# (423 `JAstrlist DC.L pr1str`, 425 `DC.L pf1str`) move from $02A9/$02B1 to $03C0/$03C8 (+$117).
DIALOG_R4 = {(1, 0x03C0), (1, 0x03C8)}

RELOC_RE = re.compile(
    r"cRELOC\s+size=(\d+)\s+shift=(-?\d+)\s+off=\$([0-9A-Fa-f]+)"
)
SEG_RE = re.compile(r'^  segment (\d+) ')


def run(cmd):
    return subprocess.run(
        cmd, capture_output=True, text=True, timeout=300, errors="replace"
    )


def size4_sites(dumpiigs, path):
    out, cur = set(), -1
    for line in run([dumpiigs, path]).stdout.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = int(m.group(1))
            continue
        m = RELOC_RE.search(line)
        if m and int(m.group(1)) == 4 and int(m.group(2)) == 0:
            out.add((cur, int(m.group(3), 16)))
    return out


def check_dialogdata(args, inc) -> int:
    import corpus_location

    src_root = corpus_location.find_corpus()
    if not src_root:
        return -1  # skip to fixture
    src = os.path.join(
        src_root, "GSToolbox", "PrinterDrivers", "LW", "dialogdata.asm"
    )
    if not os.path.isfile(src):
        return -1
    with tempfile.TemporaryDirectory() as td:
        omf = os.path.join(td, "dialogdata.omf")
        back_s = os.path.join(td, "back.s")
        back = os.path.join(td, "back.omf")
        cmd = [args.asmiigs, src, "-o", omf] + inc
        r = run(cmd)
        if r.returncode != 0:
            print("FAIL: dialogdata did not assemble\n" + (r.stderr or r.stdout)[-2000:])
            return 1
        orig = size4_sites(args.dumpiigs, omf)
        need = DIALOG_R4
        if not need.issubset(orig):
            print("FAIL: fixture R4 sites missing from original: %r" % sorted(need - orig))
            return 1
        r = run([args.deasmiigs, omf, "--equates", "--clean", "-o", back_s])
        if r.returncode != 0:
            print("FAIL: deasmiigs refused dialogdata\n" + (r.stderr or r.stdout)[-1500:])
            return 1
        text = open(back_s, encoding="utf-8", errors="replace").read()
        # Historical failure shapes on these sites
        if re.search(r"DW\s+\$008B\b", text) and re.search(r"DW\s+\$0000\b", text):
            # only fail if the abs pair replaced the DL (still present after fix as other fields)
            pass
        if re.search(r"^\s*SPE1STR\s+EQU\s+\$", text, re.M):
            # SPE1STR EQU is the lost-label shape for $02FE
            if "DL      SPE1STR" in text or "DL       SPE1STR" in text:
                print("FAIL: SPE1STR is orphan EQU while still used in DL")
                return 1
        r = run([args.asmiigs, back_s, "-o", back] + inc)
        if r.returncode != 0:
            print("FAIL: dialogdata reassembly failed\n" + (r.stderr or r.stdout)[-2000:])
            return 1
        rt = size4_sites(args.dumpiigs, back)
        lost = sorted(need - rt)
        if lost:
            print("FAIL: lost dialogdata R4 sites %r" % lost)
            print("  abs DW/EQU shapes still present:"
                  " DW008B=%s SPE1STR_EQU=%s"
                  % (bool(re.search(r"DW\s+\$008B\b", text)),
                     bool(re.search(r"^\s*SPE1STR\s+EQU\s+\$", text, re.M))))
            return 1
        print("PASS: R4 DL/DW dialogdata sites %s kept" % sorted(need))
        return 0


def check_fixture(args) -> int:
    with tempfile.TemporaryDirectory() as td:
        s = os.path.join(td, "r4dl.s")
        omf = os.path.join(td, "r4dl.omf")
        out = os.path.join(td, "back.s")
        rt = os.path.join(td, "back.omf")
        open(s, "w", newline="\n").write(FIXTURE)
        r = run([args.asmiigs, s, "-o", omf])
        if r.returncode != 0:
            print("FAIL: fixture assemble\n" + r.stdout + r.stderr)
            return 1
        ra = size4_sites(args.dumpiigs, omf)
        if len(ra) < 2:
            print("FAIL: need 2 R4 in fixture, got %r" % sorted(ra))
            return 1
        r = run([args.deasmiigs, omf, "--equates", "--clean", "-o", out])
        if r.returncode != 0:
            print("FAIL: deasm refused\n" + r.stdout + r.stderr)
            return 1
        r = run([args.asmiigs, out, "-o", rt])
        if r.returncode != 0:
            print("FAIL: reassemble\n" + r.stdout + r.stderr)
            return 1
        rb = size4_sites(args.dumpiigs, rt)
        if ra != rb:
            print("FAIL: R4 round-trip orig=%r back=%r" % (sorted(ra), sorted(rb)))
            return 1
        print("PASS: R4 DL adjacent-label fixture kept %d sites" % len(ra))
        return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    inc = []
    try:
        import corpus_location
        SRC = corpus_location.find_corpus()
        ORCA = corpus_location.find_orca()
        if SRC and ORCA:
            # ORCA's AppleUtil M16.Util stands in for Apple's MPW M16.UTIL: its macros take
            # ORCA argument grammar (ledger ASM-244: expanded with MPW grammar, `str 'All'`
            # is `dc i1'5',C''All''`, an Operand Syntax error; before, silently one byte).
            inc = list(corpus_location.orca_utility_argument_flags(ORCA))
            GT = os.path.join(SRC, "GSToolbox")
            for d in [
                os.path.join(ORCA, "AInclude"),
                os.path.join(ORCA, "AppleUtil"),
                os.path.join(ORCA, "m2defs"),
                os.path.join(SRC, "GS.OS", "Common"),
                SRC,
                GT,
            ]:
                if os.path.isdir(d):
                    inc += ["-I", d]
            rc = check_dialogdata(args, inc)
            if rc >= 0:
                return rc
    except Exception as e:
        print("NOTE: corpus path unavailable (%s); using fixture" % e)
    return check_fixture(args)


if __name__ == "__main__":
    sys.exit(main())
