#!/usr/bin/env python3
"""A data-record EQU does not take another module's exported label of the same name.  Ledger ASM-246.

MPW 3.0 Assembler Reference p. 16: a definition inside a code or data module is
local to it, and the same identifier may be used in other modules without a
conflict; p. 86: EXPORT acts within the scope where it is written, before the
definition.  GS/OS 6.0.1 DOS3.3.FST includes param.records, whose data records
(`get_file_info0 record`) define `access equ DummyPC` through the WORD macro,
and DOS.FST.storage, whose `global_params PROC EXPORT` says `EXPORT access` /
`access ds 1`.  asmiigs gave the record EQU the label's EXPORTED flag and defined
a second exported `access`: `MULTIDEF 'access' ... value FROZEN at first-def`.

Checks: no MULTIDEF; `sta access` is the label (8D 03 00); `lda #info0.access`
is 2 and `lda #info1.access` is 4 (each record's own offset); an EQU that
EXPORT names inside a data record is still that record's exported equate.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def listing_bytes(lst: str, line_no: int) -> str:
    """The hex bytes the listing shows for source line `line_no` (first listed row)."""
    for row in lst.splitlines():
        m = re.match(r"\s*(\d+)\s+([0-9A-F]{6})\s+((?:[0-9A-F]{2} )+)", row)
        if m and int(m.group(1)) == line_no:
            return m.group(3).strip()
    return ""


def assemble(asm: str, tmp: str, name: str, text: str):
    src = os.path.join(tmp, name + ".aii")
    with open(src, "w", newline="\n") as f:
        f.write(text)
    obj, lst = os.path.join(tmp, name + ".o"), os.path.join(tmp, name + ".lst")
    r = subprocess.run([asm, src, "-o", obj, "-l", lst], cwd=tmp, capture_output=True, text=True)
    listing = open(lst, encoding="latin1").read() if os.path.exists(lst) else ""
    return r.returncode, r.stdout + r.stderr, listing


def finish() -> int:
    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS")
    return 0

SRC = """\
                MACRO
&lab            WORD
&lab            equ DummyPC
DummyPC         SET DummyPC+2
                MEND
info0           record
DummyPC         set 0
pcount          word
access          word
                endr
info1           record
DummyPC         set 0
pcount          word
pathname        word
access          word
                endr
G               PROC EXPORT
                EXPORT access
                lda  #0
access          ds   1
                ENDP
C               PROC EXPORT
                sta  access
                lda  #info0.access
                lda  #info1.access
                rts
                ENDP
                END
"""

SRC_EXPORTED = """\
blk             record
                EXPORT  blk_len:equ
first           dc.w    1
second          dc.w    2
blk_len         equ     *-first
                endr
U               PROC EXPORT
                lda  #blk_len
                rts
                ENDP
                END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-recfield-") as tmp:
        rc, out, lst = assemble(a.asmiigs, tmp, "rf", SRC)
        check("rc 0", rc == 0, out.strip()[:200])
        check("no MULTIDEF", "MULTIDEF" not in out, out.strip()[:200])
        check("sta access is the exported label (8D 03 00)", listing_bytes(lst, 23) == "8D 03 00", listing_bytes(lst, 23))
        check("lda #info0.access is 2", listing_bytes(lst, 24) == "A9 02 00", listing_bytes(lst, 24))
        check("lda #info1.access is 4", listing_bytes(lst, 25) == "A9 04 00", listing_bytes(lst, 25))
        rc, out, lst = assemble(a.asmiigs, tmp, "rx", SRC_EXPORTED)
        check("EXPORT name:equ in a data record: rc 0, no MULTIDEF", rc == 0 and "MULTIDEF" not in out, out.strip()[:200])
        check("EXPORT name:equ in a data record: lda #blk_len is 4", listing_bytes(lst, 8) == "A9 04 00", listing_bytes(lst, 8))
    return finish()


if __name__ == "__main__":
    sys.exit(main())
