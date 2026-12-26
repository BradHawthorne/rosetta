#!/usr/bin/env python3
"""An OMF object's entry, MLI parameter blocks, the width after a return.  Ledger DSM-117.

With no ENTRY field the loader scanned the whole object for the first
`clc / xce` and took it as the program entry.  GQuit's lies in seg_b0, so
`setup` at $6800 ("Standard entry point is at $6800") was never traced.  The
ProDOS 8 inline parameter block (`jsr $BF00 / DC.B call / DC.W params`)
printed its relocatable pointer as a literal (BootLog16's OPEN).  And after
an instruction that ends the flow the emit walk kept its width: SCM's
`deref_int`, after `sep #$30 / rts`, called from 16-bit code and traced
16/16, was printed `ldy #$02 / brk #$B7`.

Checks (default options):
  - `Main` (offset 0, no ENTRY field; `Mode` later opens `clc / xce`)
    is decoded: it opens `lda #$1234`;
  - the MLI call's `DW` names its parameter block;
  - `Deref` (after `Wide`'s `sep #$30 / rts`, called from 16-bit code)
    decodes `ldy #$0002 / lda [$F8],y`;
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
\t\tlda\t#$1234
\t\tsta\t$10
\t\tjsr\tWide
\t\tjsr\tNarrow
\t\tjsr\tDeref
\t\tjsl\tMode
\t\trtl
Wide\t\trep\t#$30
\t\tlda\t#$5678
\t\tsep\t#$30
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\trts
\t\tLONGA\tON
\t\tLONGI\tON
Deref\t\tldy\t#$0002
\t\tlda\t[$F8],y
\t\tsta\t$FA
\t\trts
Narrow\t\tsep\t#$30
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tjsr\t$BF00
\t\tdc.b\t$C8
\t\tdc.w\tParms
\t\trep\t#$30
\t\tLONGA\tON
\t\tLONGI\tON
\t\trts
Parms\t\tdc.b\t3,0,0
\t\tENDP
Mode\t\tPROC
\t\tclc
\t\txce
\t\trep\t#$30
\t\tlda\t#$9ABC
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
    with tempfile.TemporaryDirectory(prefix="dsm117_") as td:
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
        main_ = body(text, "Main")
        if not main_ or not re.match(r"lda\s+#\$1234$", main_[0]):
            fails.append("Main is not decoded from offset 0: %r" % main_[:3])
        dw = [x for x in main_ if x.startswith("DW")]
        if not dw or re.match(r"DW\s+\$", dw[0]):
            fails.append("the MLI parameter block is a literal: %r" % dw[:1])
        k = [i for i, x in enumerate(main_) if re.match(r"ldy\s+#\$0002$", x)]
        if not k or k[0] + 1 >= len(main_) or \
                not re.match(r"lda\s+\[\$F8\],Y$", main_[k[0] + 1], re.I):
            fails.append("Deref is not decoded 16-bit: %r" %
                         [x for x in main_ if x.startswith(("ldy", "brk"))][:3])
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
    print("PASS: OMF entry at offset 0; MLI blocks and post-return widths hold")
    return 0


if __name__ == "__main__":
    sys.exit(main())
