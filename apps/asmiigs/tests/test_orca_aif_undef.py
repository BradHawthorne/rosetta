#!/usr/bin/env python3
"""ORCA AIF: a label that is not defined has the value $8000.  Ledger ASM-232.

Asm65816 2.1.0 FSntx AIF1 is `JSR OPRF / JSR FEVAL`, then the branch is taken
when OPV is not 0 -- there is no unresolved check.  FEval SLBEV gives a label
it cannot find TOK_ISP 1, and SUSTN replaces its value: "use $8000 for
external labels".  So `AIF nowhere,.x` branches, `nowhere=$8000` is true,
`nowhere-$8000` and `.not.nowhere` are false, in a macro and in open code.

Evidence from Byte Works' own build: Asm65816's FKeep.asm KP2 uses the Asm.mac
ADD4 macro as `ADD4 MARK,#MAXBCNT`.  ADD4 picks its short path when
`AIF &C>=65536,.A` (with &C = MAXBCNT) is false; $8000 < 65536, and the
shipped Asm65816 2.1.0 binary has the short form at file offset $56AB:
18 AD 0F 0B 69 40 00 8D 0F 0B 90 03 EE 11 0B (CLC / LDA / ADC # / STA / BCC /
INC hi).  asmiigs gave a token comparison of the TEXT "maxbcnt" with "65536",
took the long path, and treated an undefined label in an open-code AIF as an
error.

A macro operand with `=` is written quoted (`tst 'nowhere=$8000'`): unquoted
it is an ORCA keyword parameter (FMcro SMOPN EN8-EN15, ledger ASM-238) and
`nowhere` names no parameter (error 22).  STEVL drops the quotes, so &c is
the same text.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

MACRO = (" macro\n"
         "&l tst &c\n"
         " aif &c,.yes\n"
         " dc i1'1'\n"
         " mexit\n"
         ".yes\n"
         " dc i1'2'\n"
         " mend\n")
# (condition, branch taken in Asm65816)
CASES = [("nowhere", True), ("nowhere=$8000", True), ("nowhere=1", False),
         ("nowhere-$8000", False), (".not.nowhere", False), ("nowhere=0", False),
         ("nowhere+1", True), ("0", False), ("here=7", True)]
OPEN = ("         aif   nowhere2,.y2\n"
        "         dc    i1'1'\n"
        ".y2\n"
        "         aif   nowhere2=$8000,.y3\n"
        "         dc    i1'1'\n"
        ".y3\n"
        "         aif   nowhere2-$8000,.y4\n"
        "         dc    i1'4'\n"
        ".y4\n")
# The ADD4 decision, reduced to its Asm.mac lines (the full macro needs the
# ~SETM/~LDA/~OP family, and external/ is not part of a checkout).
ADD4 = (" macro\n"
        "&lab add4 &m1,&m2,&m3\n"
        " lclc &c\n"
        " aif c:&m3,.a\n"
        "&c amid \"&m2\",1,1\n"
        " aif \"&c\"<>\"#\",.a\n"
        "&c amid \"&m2\",2,l:&m2-1\n"
        " aif &c>=65536,.a\n"
        " clc\n"
        " lda &m1\n"
        " adc &m2\n"
        " sta &m1\n"
        " bcc ~&syscnt\n"
        " inc 2+&m1\n"
        "~&syscnt anop\n"
        " ago .c\n"
        ".a\n"
        " clc\n"
        " lda &m1\n"
        " adc &m2\n"
        " sta &m1\n"
        " lda 2+&m1\n"
        " adc #0\n"
        " sta 2+&m1\n"
        ".c\n"
        " mend\n")
FULL_MAC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..",
                        "external", "ORCA", "Sources", "Asm65816.2.1.0", "Asm.mac")


def run(cmd, cwd=None):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                          timeout=60, cwd=cwd)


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
        def assemble(stem, src):
            s, o = os.path.join(tmp, stem + ".asm"), os.path.join(tmp, stem + ".omf")
            with open(s, "w", newline="\n") as f:
                f.write(src)
            r = run([a.asmiigs, "--dialect-orca", s, "-o", o], cwd=tmp)
            msg = (r.stdout + r.stderr).strip()
            check(r.returncode == 0, "assemble " + stem, msg[:400])
            if r.returncode != 0:
                return None
            b = open(o, "rb").read()
            disp = b[0x2A] | (b[0x2B] << 8)
            return b, disp, msg

        body = "".join("         tst   %s\n" % ("'%s'" % c if "=" in c else c)
                       for c, _ in CASES)
        got = assemble("m", MACRO + "main     start\n" + body + OPEN +
                       "         rtl\nhere     equ   7\n         end\n")
        if got:
            b, disp, _ = got
            # one CONST record: opcode, then the bytes
            data = b[disp + 1:disp + 1 + len(CASES) + 2]
            for i, (c, want) in enumerate(CASES):
                check(data[i] == (2 if want else 1), "macro AIF %s -> %s" % (c, want), data.hex())
            check(data[len(CASES):len(CASES) + 2] == bytes([0x04, 0x6B]),
                  "open-code AIF: nowhere2 and nowhere2=$8000 branch, nowhere2-$8000 does not",
                  b[disp:disp + 16].hex())

        # An external label (here made one by `ldx #ext`) is $8000 as well.
        got = assemble("x", MACRO + "main     start\n         ldx   #ext\n"
                       "         tst   'ext=0'\n         tst   'ext=$8000'\n"
                       "         aif   ext=$8000,.y1\n         dc    i1'4'\n.y1\n"
                       "         rtl\n         end\n")
        if got:
            b, disp, _ = got
            tail = b[disp:]
            i = tail.find(b"\x00", tail.find(b"ext")) + 1   # end of the BEXPR
            check(tail[i:i + 4] == bytes([0x03, 0x01, 0x02, 0x6B]),
                  "external: ext=0 false, ext=$8000 true (macro and open code)", tail[:32].hex())
        got = assemble("k", ADD4 + "keep     start\n         add4  mark,#maxbcnt\n"
                       "         rtl\nmark     ds    4\n         end\n")
        if got:
            b, disp, _ = got
            body = b[disp:]
            # short path: ... 90 03 EE (BCC +3, INC abs) and no ADC #0
            check(b"\x90\x03\xee" in body and b"\x69\x00\x00" not in body,
                  "ADD4 MARK,#MAXBCNT takes the short path (shipped Asm65816 $56AB)", body[:48].hex())

        if os.path.exists(FULL_MAC):
            import shutil
            shutil.copy(FULL_MAC, os.path.join(tmp, "asm.mac"))
            got = assemble("f", "         mcopy asm.mac\nkeep     start\n         longa on\n"
                           "         add4  mark,#maxbcnt\n         rtl\nmark     ds    4\n         end\n")
            if got:
                b, disp, _ = got
                body = b[disp:]
                check(b"\x90\x03\xee" in body, "Asm.mac ADD4 MARK,#MAXBCNT: short path", body[:48].hex())
        else:
            print("SKIP  Asm.mac not present (external/ is not in a checkout)")
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())