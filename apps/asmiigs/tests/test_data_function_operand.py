#!/usr/bin/env python3
"""A data directive must not split an expression function's arguments.  ASM-54.

`DW`/`DL` found the end of each operand with `strchr(p, ',')` -- the first comma
anywhere.  An expression function's argument list contains one, so
`DW &SEGREF(SEGB,$0004)` was cut into `&SEGREF(SEGB` and `$0004)`: the first
half reported by ASM-52 as an unresolved external and assembled as `00 00`, the
second half assembled as a second entry.  Two words where the source wrote one,
with a warning and exit 0.

The fix is scoped to operands that START with `&`, and the third case below is
why.  Tracking paren depth over EVERY operand moved
`GSToolbox/ControlMgr/ControlMgr.asm`, whose data operands carry trailing
comments like `(added oct 3 88)` -- parens in prose are not syntax, and counting
them changes where the split lands.  That module is the only one in a 127-module
corpus that noticed, and it noticed immediately.

So this asserts three things: the function survives, ordinary comma-separated
values still split, and a parenthesised comment still does not.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "..", "..", "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

FUNC = """         MACHINE 65816
         LONGA OFF
         LONGI OFF
SEGA     PROC
         DW    &SEGREF(SEGB,$0004)
         RTL
         ENDP
SEGB     PROC
         DB    $11,$22,$33,$44
tgt      DB    $AA,$BB
         ENDP
"""

LIST = """         MACHINE 65816
S        PROC
         DW    $1111,$2222,$3333
         ENDP
"""

COMMENT = """         MACHINE 65816
S        PROC
         DW    $1111,$2222 ; two words (added oct 3 88)
         ENDP
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=180,
                          errors="replace")


def build(args, td, name, src):
    s = os.path.join(td, name + ".s")
    o = os.path.join(td, name + ".omf")
    with open(s, "w", newline="\n") as fh:
        fh.write(src)
    r = run([args.asmiigs, s, "-o", o])
    if r.returncode != 0:
        return None, None, (r.stdout + r.stderr)[-200:]
    segs = segment_code(o)
    code = b"".join(d for _, d in segs) if segs else b""
    return o, code, None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    fails = []
    with tempfile.TemporaryDirectory() as td:
        # 1. the function's arguments stay together and it relocates
        o, code, err = build(args, td, "func", FUNC)
        if err:
            fails.append("&SEGREF in a DW did not assemble: " + err)
        else:
            dump = run([args.dumpiigs, o]).stdout
            n = len(re.findall(r"cINTERSEG", dump))
            if n != 1:
                fails.append("expected exactly one cINTERSEG from "
                             "`DW &SEGREF(SEGB,$0004)`, got %d -- the operand "
                             "was split at the argument comma (ASM-54)" % n)
            if b"\x04\x00" not in code:
                fails.append("the DW did not assemble to $0004; bytes: %s"
                             % code.hex())

        # 2. ordinary comma-separated values still split
        _, code2, err2 = build(args, td, "list", LIST)
        if err2:
            fails.append("a plain DW list did not assemble: " + err2)
        elif code2[:6] != bytes([0x11, 0x11, 0x22, 0x22, 0x33, 0x33]):
            fails.append("`DW $1111,$2222,$3333` no longer splits into three "
                         "words; bytes: %s" % code2.hex())

        # 3. a parenthesised COMMENT must not be treated as syntax.  This is the
        #    case that made the first version of the fix move ControlMgr.asm.
        _, code3, err3 = build(args, td, "comment", COMMENT)
        if err3:
            fails.append("a DW with a parenthesised comment did not assemble: "
                         + err3)
        elif code3[:4] != bytes([0x11, 0x11, 0x22, 0x22]):
            fails.append("`DW $1111,$2222 ; ... (added oct 3 88)` no longer "
                         "splits into two words -- parens in prose are being "
                         "counted as syntax; bytes: %s" % code3.hex())

    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: a function operand survives, plain lists still split, and a "
          "parenthesised comment is not syntax")
    return 0


if __name__ == "__main__":
    sys.exit(main())
