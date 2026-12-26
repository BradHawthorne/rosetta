#!/usr/bin/env python3
"""ORCA/APW: an equate whose operand is an attribute of an external label.
Ledger ASM-241.

Asm65816 2.1.0 FEval SATRB: `L:name` of a label not in the segment is
TOK_ISP 3, the length attribute of an external label, which the linker
supplies (OMF expression operator $84).  FSntx PIMDR EV4: an EQU whose
operand is not a constant is kept as an expression label (LBEXPR), and a use
of the label lists the equate's tokens into its own operand.  So
`y equ l:nowhere` then `dc i1'y'` is the same as `dc i1'l:nowhere'`.

asmiigs kept such an equate's text (ASM-235) but expanded it after the
attribute rewrite, so the attribute in it was never handled: `dc i1'y'`,
`lda #y` and `lda y` assembled 0 (the first with the warning
"External reference: l", the others with none).  Each use of an equate must
assemble exactly as its operand written in place.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import tempfile

EQUS = ("y        equ   l:nowhere\n"
        "z        equ   l:nowhere+1\n")
USES = [("dc i1", "         dc    i1'%s'\n"),
        ("dc i2", "         dc    i2'%s'\n"),
        ("lda #", "         lda   #%s\n"),
        ("lda", "         lda   %s\n")]


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=60)


def body(path):
    b = open(path, "rb").read()
    return b[int.from_bytes(b[42:44], "little"):]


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
        def assemble(tag, src):
            s, o = os.path.join(tmp, tag + ".asm"), os.path.join(tmp, tag + ".omf")
            with open(s, "w", newline="\n") as f:
                f.write(src)
            r = run([a.asmiigs, "--dialect-orca", s, "-o", o])
            ok = r.returncode == 0 and os.path.exists(o)
            return (body(o) if ok else None), r.stdout + r.stderr
        for label, text in (("y", "l:nowhere"), ("z", "l:nowhere+1")):
            for what, form in USES:
                tag = "%s_%s" % (label, what.replace(" ", "").replace("#", "imm"))
                via, out_via = assemble(tag + "_e", "main     start\n" + EQUS + form % label +
                                        "         rtl\n         end\n")
                direct, out_direct = assemble(tag + "_d", "main     start\n" + EQUS + form % text +
                                              "         rtl\n         end\n")
                check(via is not None and via == direct and b"\x84" in direct,
                      "%s %s assembles as %s %s (linker length attribute)" % (what, label, what, text),
                      "via=%s direct=%s" % (via.hex() if via else via, direct.hex() if direct else direct))
                check("External reference: l " not in out_via,
                      "%s %s: no warning naming 'l'" % (what, label), out_via[:200])
    print("%d failure(s)" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())