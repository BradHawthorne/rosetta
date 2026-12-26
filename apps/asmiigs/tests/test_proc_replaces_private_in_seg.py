#!/usr/bin/env python3
"""In a shared SEG, a PROC replaces an earlier PROC's private label of its name,
and that label stops moving the PROC's symbol during layout.  Ledger ASM-101.

A.U.G/Installer/Main.asm, one `Seg 'Main'`:

    StandardProgram Proc
             dc.w inControl         ; line 713, its task table
    inControl                       ; line 895, "(Local subroutine)"
    CustomProgram ProcName
             Import inControl
             dc.w inControl         ; line 1586, its task table
    KeyDown  Proc
             Import inControl
             bne inControl          ; line 1818
    inControl Proc                  ; line 1857

The private label took the raw name, `inControl Proc` collided (MULTIDEF, frozen
at the label's pass-1 value), and CustomProgram's entry and KeyDown's branch went
to $04D9 -- neither routine.  Once the PROC owns the name, the private label must
also stop writing its own address into the symbol during the layout walks, or
KeyDown's branch is sized long against it and emitted short against the PROC,
and the layout slips.

Checks: no MULTIDEF; Std's `dc.w Hit` keeps Std's private Hit; Cust's `dc.w Hit`
and Key's `bne Hit` reach `Hit PROC`, at the address the PROC really has.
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
         SEG 'Main'
Std      PROC
         dc.w Hit
Hit      rts
         ds 200
         ENDP
Cust     PROC
         IMPORT Hit
         dc.w Hit
         ENDP
Key      PROC
         IMPORT Hit
         bne Hit
         rts
         ENDP
Hit      PROC
         lda #1
         rts
         ENDP
         END
"""
# Layout: Std $0000 (dc.w, Hit at $0002, ds 200 -> ends $00CB); Cust $00CB (dc.w);
# Key $00CD: bne (2 bytes), rts -> Hit PROC at $00D0.
STD_HIT, PROC_HIT, KEY = 0x0002, 0x00D0, 0x00CD


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402
    with tempfile.TemporaryDirectory(prefix="asm101_") as td:
        s, o = os.path.join(td, "u.s"), os.path.join(td, "u.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([os.path.abspath(a.asmiigs), s, "-o", o], capture_output=True,
                           text=True, timeout=120, errors="replace")
        if r.returncode or not os.path.exists(o):
            print("FAIL: the fixture did not assemble: " + (r.stderr or r.stdout)[-300:])
            return 1
        code = dict(segment_code(o)).get("Main", b"")
    fails = []
    if "MULTIDEF" in r.stderr + r.stdout:
        fails.append("MULTIDEF reported for Hit")
    w = lambda off: code[off] | code[off + 1] << 8 if len(code) > off + 1 else None  # noqa: E731
    if w(0) != STD_HIT:
        fails.append("Std's `dc.w Hit` should be its own Hit $%04X, got %r" % (STD_HIT, w(0)))
    if w(0xCB) != PROC_HIT:
        fails.append("Cust's `dc.w Hit` should be Hit PROC $%04X, got %r" % (PROC_HIT, w(0xCB)))
    want_bne = bytes([0xD0, PROC_HIT - (KEY + 2)])
    if code[KEY:KEY + 2] != want_bne:
        fails.append("Key's `bne Hit` should be %s (short, to Hit PROC), got %s"
                     % (want_bne.hex(" "), code[KEY:KEY + 5].hex(" ")))
    if code[PROC_HIT:PROC_HIT + 3] != bytes([0xA9, 0x01, 0x00]):
        fails.append("Hit PROC should start at $%04X with A9 01 00, found %s"
                     % (PROC_HIT, code[PROC_HIT:PROC_HIT + 3].hex(" ")))
    if fails:
        for f in fails:
            print("FAIL: " + f)
        return 1
    print("PASS: the PROC replaces the earlier private label of its name in the SEG")
    return 0


if __name__ == "__main__":
    sys.exit(main())
