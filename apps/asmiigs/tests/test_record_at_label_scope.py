#!/usr/bin/env python3
"""@-labels inside a data record keep their outer-label scope.  Ledger ASM-247.

MPW 3.0 Assembler Reference p. 17: an @-label's scope extends to the nearest
label that does not begin with @, and the same @-label may be redefined in
another scope.  The GS/OS 6.0.1 printer drivers' dialogdata sources
(HP.DESKJET, LQ, NEW.IW dialogdata.aii; TABASCO dialogdata.a) reuse `@Title`,
`@TitleStart` and `@TitleEnd` under each item of `DialogDataRec record export`.
asmiigs also defined a qualified `DialogDataRec.@Title` for each, one name for
every scope: `MULTIDEF 'DialogDataRec.@Title' ... value FROZEN at first-def`.

Checks: no MULTIDEF; each `dc.l @Title` holds its own item's string (06, 0D);
a plain member is still reachable qualified (`DialogDataRec.okItem` is 7).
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
DialogDataRec   record  export
cancelItem      dc.w    9
                dc.l    @Title
@Title          dc.b    'C'
cancelKey       equ     27
okItem          dc.w    9
                dc.l    @Title
@Title          dc.b    'O'
                endr
U               PROC EXPORT
                lda  #DialogDataRec.okItem
                rts
                ENDP
                END
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-recat-") as tmp:
        rc, out, lst = assemble(a.asmiigs, tmp, "ra", SRC)
        check("rc 0", rc == 0, out.strip()[:200])
        check("no MULTIDEF", "MULTIDEF" not in out, out.strip()[:200])
        check("cancelItem's dc.l @Title is its own string ($06)", listing_bytes(lst, 3) == "06 00 00 00", listing_bytes(lst, 3))
        check("okItem's dc.l @Title is its own string ($0D)", listing_bytes(lst, 7) == "0D 00 00 00", listing_bytes(lst, 7))
        check("DialogDataRec.okItem is still a member (7)", listing_bytes(lst, 11).startswith("A9 07 00"), listing_bytes(lst, 11))
    return finish()


if __name__ == "__main__":
    sys.exit(main())
