#!/usr/bin/env python3
"""An EXPORTed label of a file-scope ENTRY name takes over an earlier PROC's
label of that name.  Ledger ASM-99.

GSToolbox/MediaCtlTool/MediaCtrlMgr.asm:

             ENTRY Err0 ... Err10, Err12 ...   ; file scope, line 161-167
    MCGetErrorMsg PROC
             dc.w Err10                        ; its message table
    Err10    str 'Tool038 was already started.' ; private message string
             ENDP
    DummyDriver PROC
             jmp (ProcList,x)
    ProcList DC.L Err10                        ; 13 MCJogN
             ENDP
    Errs     PROC
             EXPORT Err10
    Err10    jsr SetupFrame ...                ; the error stub
             ENDP

The ENTRY list names the even-numbered error stubs in Errs.  The message string
came first and kept the name (MULTIDEF, value frozen), so DummyDriver's MCJogN
and MCWaitRawData entries jumped into text.  The EXPORTed label takes over the
provisional definition, as a PROC of the name does; MCGetErrorMsg keeps its
string through its per-PROC alias.

Checks: no MULTIDEF; Msg's `dc.w Stub` holds its own string ($0004); Disp's
`dc.l Stub` holds the EXPORTed stub ($000D).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

SRC = """         MACHINE M65816
         LONGA ON
         LONGI ON
         ENTRY Stub
         SEG 'CODE'
Msg      PROC
         dc.w Stub
         dc.w 0
Stub     dc.b 3,'msg'
         ENDP
Disp     PROC
         dc.l Stub
         ENDP
Errs     PROC
         nop
         EXPORT Stub
Stub     rtl
         ENDP
         END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    with tempfile.TemporaryDirectory(prefix="asm99_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(a.asmiigs), s, "-o", o], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if r.returncode or not os.path.exists(o):
            print("FAIL: the fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        code = dict(segment_code(o)).get("CODE", b"")
    fails = []
    if "MULTIDEF" in r.stderr + r.stdout:
        fails.append("MULTIDEF reported for Stub")
    want = [(0x00, "04 00", "Msg: dc.w Stub (Msg's own string)"),
            (0x08, "0D 00 00 00", "Disp: dc.l Stub (the EXPORTed stub)")]
    for off, hx, what in want:
        n = len(hx.split())
        got = code[off:off + n].hex(" ").upper()
        if got != hx:
            fails.append("%s at $%04X should be %s, got %s" % (what, off, hx, got or "nothing"))
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: the EXPORTed label takes over the ENTRY name; the earlier label stays local")
    return 0


if __name__ == "__main__":
    sys.exit(main())
