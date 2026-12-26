#!/usr/bin/env python3
"""Gap recovery's fall-through needs an instruction that falls into the gap.
Ledger DSM-124.

`recover_code_gaps` treated a gap as the continuation of the code before it
when the single byte before the gap was not a terminal opcode -- but that
byte is as often an operand byte (a backward `brl` ends in `$FF`) or a
table entry -- and then decoded the gap in emulation state (8/8) whatever
the width of the code before it.

DSM-124 calls a gap a fall-through only when a traced instruction ends
exactly at it, decoded in one known M/X state, and does not end the flow
(return, JMP/JML/BRA/BRL, BRK, COP, STP); the gap is then decoded in the
state that instruction leaves.

Checks (default options, 16-bit object):
  - the seven bytes after Main's backward `brl Back` (`dc.b $A9,$34,$12,
    $85,$10,$EA,$EA`) are not decoded: a `brl` does not fall through;
  - an unreferenced segment that opens with a gap is decoded in the
    segment's entry state (16/16): `Stub` reads `ldx #$0002 / bra Fin`,
    not `ldx #$02 / brk`;
  - an unreferenced parameter block (`Parms dc.w 6,5,0`) stays data: a BRK
    or COP does not end a standalone gap as "code";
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
\t\tjsl\tTail
\t\tbra\tGo
Back\t\trtl
Go\t\tbrl\tBack
\t\tdc.b\t$A9,$34,$12,$85,$10,$EA,$EA
Tab\t\tdc.w\t1,2,3
\t\tENDP
Tail\t\tPROC\tEXPORT
\t\tlda\t#$1234
\t\tsep\t#$20
\t\tLONGA\tOFF
\t\tlda\t#$12
\t\tsta\t$10
\t\trep\t#$20
\t\tLONGA\tON
\t\trtl
\t\tENDP
Stub\t\tPROC
\t\tldx\t#$0002
\t\tbra\tFin
\t\tnop
Fin\t\trtl
\t\tENDP
Parms\t\tPROC
\t\tdc.w\t6,5,0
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
    with tempfile.TemporaryDirectory(prefix="dsm124_") as td:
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
        main_b = body(text, "Main")
        brl_i = next((k for k, x in enumerate(main_b) if x.startswith("brl")), None)
        if brl_i is None:
            fails.append("Main has no brl: %r" % main_b[:12])
        else:
            after = main_b[brl_i + 1:brl_i + 2]
            if any(re.match(r"^[a-z]{3}\b", x) for x in after):
                fails.append("bytes after Main's brl decoded as code: %r" % after)
        stub = body(text, "Stub")
        if not stub or not re.match(r"^ldx\s+#\$0002\b", stub[0]):
            fails.append("Stub not decoded 16-bit from its start: %r" % stub[:4])
        parms = body(text, "Parms")
        if any(re.match(r"^[a-z]{3}\b", x) for x in parms):
            fails.append("parameter block Parms decoded as code: %r" % parms[:4])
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
    print("PASS: gap recovery continues only from an instruction that falls into the gap")
    return 0


if __name__ == "__main__":
    sys.exit(main())
