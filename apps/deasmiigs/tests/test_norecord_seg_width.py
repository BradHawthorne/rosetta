#!/usr/bin/env python3
"""Record-free segments: width and entry evidence.  Ledger DSM-113.

DSM-107 lets an object's records choose its entry width and lists each
segment whose own records disagree; a segment with no records kept the
emulation (8/8) entry, and the tracer's seeds into it -- even a `jsr` from
16-bit code, whose state equals the program default -- were reset to 8/8.
ControlMgr's `IsItSuper` (`longa on`, `ldy #$16 / lda [<CtlPtr],y`, no
records) decoded `ldy #$16 / brk #$B7` and ran one byte into
`GetFirstSuperControl`, which then opened `DB $20`.  Four changes:

  1. a record-less segment of a native object follows the object when,
     decoded straight from its start, 16/16 reaches a return or jump with no
     BRK/COP/WDM/STP and 8/8 meets one first;
  2. an object file's EXPR-family records (imported names) count as records
     for DSM-107 and DSM-112, as RELOC and INTERSEG records do;
  3. DSM-86 seeds the target of an intersegment BRL, as of JSR/JMP/JSL/JML;
  4. DSM-112 accepts a record-free opening of at least two instructions that
     ends in RTS/RTL/RTI.

Checks (default options, the object chosen native by Main's records):
  - `IsIt PROC` (no records), called by Main, opens `ldy #$0016` and holds
    no `brk` (1);
  - `Narrow PROC` (`longa off`, `lda #$42 / sta $8D / stp`), whose 16/16
    reading meets a `brk`, keeps `lda #$42` (the LOOPX-04 shape);
  - `Quiet PROC EXPORT / clc / rtl`, called by nothing, is decoded (4);
  - `Far PROC / lda #$0000 / sta $10 / bra Far`, reached only by Main's
    `brl Far`, is decoded 16-bit (1, 3);
  - `RtiTab PROC / dc.w $0040,0 / dc.l Main` is not decoded as `rti` (4);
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
\t\tjsr\tIsIt
\t\tlda\t#Tab
\t\tsta\t$10
\t\tldy\t#Tab+2
\t\tlda\t#$1234
\t\tjsr\tIsIt
\t\tlda\t#Tab+4
\t\tjsl\tNarrow
\t\tcmp\t#3
\t\tbne\tSkip
\t\tbrl\tFar
Skip\t\trts
Tab\t\tdc.w\t1,2,3
\t\tENDP
IsIt\t\tPROC
\t\tldy\t#$16
\t\tlda\t[$10],y
\t\tbpl\tNope
\t\tldy\t#0
Out\t\tcpy\t#1
\t\trts
Nope\t\tldy\t#$1234
\t\tbra\tOut
\t\tENDP
Narrow\t\tPROC\tEXPORT
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tlda\t#$42
\t\tsta\t$8D
\t\tstp
\t\tENDP
\t\tLONGA\tON
\t\tLONGI\tON
Quiet\t\tPROC\tEXPORT
\t\tclc
\t\trtl
\t\tENDP
Far\t\tPROC
\t\tlda\t#$0000
\t\tsta\t$10
\t\tbra\tFar
\t\tENDP
RtiTab\t\tPROC
\t\tdc.w\t$0040
\t\tdc.w\t0
\t\tdc.l\tMain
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
    with tempfile.TemporaryDirectory(prefix="dsm113_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        d, r = os.path.join(td, "d.s"), os.path.join(td, "r.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        if run([a.asmiigs, s, "-o", o]).returncode:
            print("FAIL: synthetic did not assemble")
            return 1
        if run([a.deasmiigs, o, "-o", d]).returncode or not os.path.exists(d):
            print("FAIL: did not decompile")
            return 1
        text = open(d, encoding="utf-8", errors="replace").read()
        isit = body(text, "IsIt")
        if not isit or not re.match(r"ldy\s+#\$0016\b", isit[0]):
            fails.append("IsIt opens with %r, want ldy #$0016" % (isit[:1],))
        if any(x.startswith("brk") for x in isit):
            fails.append("IsIt decodes a brk: %r" % isit)
        quiet = body(text, "Quiet")
        if quiet[:2] != ["clc", "rtl"]:
            fails.append("Quiet opens with %r, want clc / rtl" % (quiet[:2],))
        rti = body(text, "RtiTab")
        if rti and re.match(r"^[a-z]{3}\b", rti[0]):
            fails.append("RtiTab decoded as an instruction: %r" % rti[0])
        far = body(text, "Far")
        if not far or not re.match(r"lda\s+#\$0000\b", far[0]):
            fails.append("Far opens with %r, want lda #$0000" % (far[:1],))
        narrow = body(text, "Narrow")
        if not narrow or not re.match(r"lda\s+#\$42\b", narrow[0]):
            fails.append("Narrow opens with %r, want lda #$42" % (narrow[:1],))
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
    print("PASS: a record-less segment that only decodes 16-bit follows the native object")
    return 0


if __name__ == "__main__":
    sys.exit(main())
