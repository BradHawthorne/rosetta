#!/usr/bin/env python3
"""A record-free segment's width from where its branches land.  Ledger DSM-115.

QuickDraw's fast-slab routines (`fBFCopySlice`: `ldy SrcFinishWord ... lda
[ScanMaskRef],y / cmp #$FFFF / beq FastWay`) carry no records, so DSM-107
kept them at the emulation entry.  DSM-113's byte rule did not flip them:
read 8-bit, `cmp #$FFFF / beq` becomes `cmp #$FF / sbc >$xxF0FF,X`, which
decodes cleanly to the return as well.  But a straight decode in the wrong
width puts the segment's own branch targets inside instructions; in the
right width they land on instruction starts.  DSM-115 lets a record-less
segment of a native object follow the object when its 16/16 straight decode
has strictly fewer in-segment branch targets off an instruction start than
its 8/8 one.

Checks (default options, the object chosen native by Main's records):
  - `Slab PROC EXPORT` (no records: a `cmp #$FFFF / beq` loop) opens
    `lda [$4C],y` followed by `cmp #$FFFF`;
  - `Narrow PROC` (`longa off`, 8-bit loop `lda $10,x / cmp #$FF / bne`),
    keeps `cmp #$FF`;
  - `Dbg PROC EXPORT` (MPW debug name: `brl Body / dc.b $71,$77,3,'Dbg' / Body jsl Main /
    lda #$1234 / sta $10 / rtl`), called by nothing, is decoded: DSM-112
    judges an opening forward `brl` at its target;
  - the decompile reassembles to the same code bytes.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

SRC = """\t\tMACHINE\tM65816
\t\tLONGA\tON
\t\tLONGI\tON
Main\t\tPROC\tEXPORT
\t\tldx\t#$0800
\t\tlda\t#Tab
\t\tsta\t$10
\t\tldy\t#Tab+2
\t\tlda\t#$1234
\t\tlda\t#Tab+4
\t\tjsl\tNarrow
\t\trtl
Tab\t\tdc.w\t1,2,3
\t\tENDP
Slab\t\tPROC\tEXPORT
\t\tldy\t$AC
\t\tsty\t$B0
Loop\t\tlda\t[$4C],y
\t\tcmp\t#$FFFF
Test\t\tbeq\tFast
\t\tsta\t$A8
\t\teor\t#$FFFF
\t\tand\t($84),y
\t\tsta\t$AA
Fast\t\tiny
\t\tiny
\t\tcpy\t$B8
\t\tbcc\tLoop
\t\tlda\t$A8
\t\tbne\tTest
\t\trtl
\t\tENDP
Narrow\t\tPROC\tEXPORT
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tldx\t#$00
Scan\t\tlda\t$10,x
\t\tcmp\t#$FF
\t\tbeq\tOut
\t\tinx
\t\tbne\tScan
Out\t\ttxa
\t\trtl
\t\tENDP
\t\tLONGA\tON
\t\tLONGI\tON
Dbg\t\tPROC\tEXPORT
\t\tbrl\tBody
\t\tdc.b\t$71,$77,3,'Dbg'
Body\t\tjsl\tMain
\t\tlda\t#$1234
\t\tsta\t$10
\t\trtl
\t\tENDP
\t\tEND
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300,
                          errors="replace")


def body(text, name):
    """Code lines of `name PROC` up to its ENDP (comments and labels stripped)."""
    out, on = [], False
    for l in text.splitlines():
        if re.match(r"^%s\s+PROC\b" % re.escape(name), l):
            on = True
            continue
        if on and re.match(r"^\s+ENDP\b", l):
            break
        if on:
            s = re.sub(r"\s*;.*$", "", l).strip()
            if l[:1] not in ("", " ", "\t"):
                s = re.sub(r"^\S+\s*", "", s)
            if s and not s.startswith("LONG"):
                out.append(s)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm115_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        ra = run([a.asmiigs, s, "-o", o])
        if ra.returncode:
            print("FAIL: synthetic did not assemble: " + (ra.stderr or ra.stdout)[-300:])
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        slab = body(text, "Slab")
        if not any(re.match(r"cmp\s+#\$FFFF\b", x) for x in slab):
            fails.append("Slab does not decode cmp #$FFFF: %r" % slab[:6])
        dbg = body(text, "Dbg")
        if not dbg or not dbg[0].startswith("brl"):
            fails.append("Dbg opens with %r, want brl" % (dbg[:1],))
        if not any(re.match(r"lda\s+#\$1234\b", x) for x in dbg):
            fails.append("Dbg does not decode lda #$1234: %r" % dbg[:6])
        narrow = body(text, "Narrow")
        if not any(re.match(r"cmp\s+#\$FF\b", x) for x in narrow):
            fails.append("Narrow does not decode cmp #$FF: %r" % narrow[:6])
        rr = run([a.asmiigs, d, "-o", r])
        if rr.returncode:
            fails.append("decompile did not reassemble: " + (rr.stderr or rr.stdout)[-300:])
        elif [c for _, c in segment_code(o)] != [c for _, c in segment_code(r)]:
            fails.append("code bytes differ after the round trip")
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: a record-free segment takes the width its branches land in")
    return 0


if __name__ == "__main__":
    sys.exit(main())
