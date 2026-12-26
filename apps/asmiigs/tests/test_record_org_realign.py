#!/usr/bin/env python3
"""A bare ORG inside a RECORD template returns to the highest offset.  Ledger ASM-150.

GS.OS/FSTs/AppleShare/Src/Equates.aii, RECORD fcr:

    shared                          ; start of variant part of record
    forkrefnum  ds.w 1              ; file fields ...
    mark        ds.l 1
    buf_start   ds.l 1
    buf_size    ds.w 1
                org shared          ; directory fields over the same bytes
    dirindex    ds.w 1
    dirid       ds.l 1
                org                 ; force realignment
    buffer
                endr

The bare `org` read its empty operand as 0, so fcr.buffer was 0 where Apple's
APPLESHARE.FST uses $28 (`adc #fcr.buffer`).

Checks (dc.w of each, linked flat):
  - after `org shared` and a shorter variant, a bare `org` lands past the
    longer variant: r.buffer = 2 + 12 = 14;
  - the variant fields overlay `shared`: r.dirindex = 2, r.dirid = 4;
  - a bare ORG after a longer second variant uses that one (s.tail = 2 + 8);
  - a bare ORG outside any record still assembles (no bytes, PC unchanged).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

T = "\t"
SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "r" + T + T + "record" + T + "0",
    "hdr" + T + T + "ds.w" + T + "1",
    "shared",
    "forkref" + T + T + "ds.w" + T + "1",
    "mark" + T + T + "ds.l" + T + "1",
    "bstart" + T + T + "ds.l" + T + "1",
    "bsize" + T + T + "ds.w" + T + "1",
    T + T + "org" + T + "shared",
    "dirindex" + T + "ds.w" + T + "1",
    "dirid" + T + T + "ds.l" + T + "1",
    T + T + "org" + T + T + T + "; force realignment",
    "buffer",
    T + T + "endr",
    "s" + T + T + "record" + T + "0",
    "h2" + T + T + "ds.w" + T + "1",
    "sh2",
    "a2" + T + T + "ds.w" + T + "1",
    T + T + "org" + T + "sh2",
    "b2" + T + T + "ds.l" + T + "2",
    T + T + "org",
    "tail",
    T + T + "endr",
    "P" + T + T + "PROC",
    T + T + "dc.w" + T + "r.buffer,r.dirindex,r.dirid,s.tail",
    T + T + "org",
    T + T + "dc.w" + T + "7",
    T + T + "ENDP", T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-recorg-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.omf"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        subprocess.run([a.linkiigs, "a.omf", "--format", "binary", "-o", "a.bin"], cwd=tmp, capture_output=True)
        p = os.path.join(tmp, "a.bin")
        img = open(p, "rb").read() if os.path.isfile(p) else b""
        w = [int.from_bytes(img[i:i + 2], "little") for i in range(0, len(img) - 1, 2)]
        check("bare org realigns past the longer variant: r.buffer = 14", w[:1] == [14], str(w))
        check("variant overlays shared: r.dirindex = 2, r.dirid = 4", w[1:3] == [2, 4], str(w))
        check("longer second variant: s.tail = 10", w[3:4] == [10], str(w))
        check("bare org outside a record leaves the PC (image 5 words)", w == [14, 2, 4, 10, 7], str(w))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
