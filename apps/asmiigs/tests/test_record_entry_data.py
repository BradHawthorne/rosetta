#!/usr/bin/env python3
"""`name RECORD ENTRY` is a data module, like `RECORD EXPORT`.  Ledger ASM-144.

GS.OS/FSTs/AppleShare/Src/Header.aii holds the FST's GS/OS command dispatch table:

    cmd_tbl     record  entry
                import  cmd_err, create, ...
    first
                dc.w    create          ; $01
                ...
                endr

asmiigs took RECORD ENTRY as EXPORT's sibling only for EXPORT: with ENTRY it read
`entry` as an origin and built an offset template, so the table emitted no bytes
while its 35 relocation records all named the next free offset of the previous
segment -- outside it -- and linkiigs refused the object.

Checks (a.aii: PROC P loads `tbl`, then `tbl record entry` with `first dc.w P`,
`dc.w P+2`, endr):
  - assembles and links;
  - the image is P's 4 bytes followed by the table's 4 bytes;
  - `lda tbl` addresses the table (4), and its words are P (0) and P+2 (2);
  - `tbl.first` names the first word (lda tbl.first is also 4).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

T = "\t"
SRC = "\n".join([T + T + "MACHINE" + T + "M65816", T + T + "LONGA" + T + "ON",
                 "P" + T + T + "PROC", T + T + "LDA" + T + "tbl", T + T + "RTL", T + T + "ENDP",
                 "Q" + T + T + "PROC", T + T + "LDA" + T + "tbl.first", T + T + "RTL", T + T + "ENDP",
                 "tbl" + T + T + "RECORD" + T + "entry",
                 "first", T + T + "DC.W" + T + "P", T + T + "DC.W" + T + "P+2",
                 T + T + "ENDR", T + T + "END", ""])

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
    with tempfile.TemporaryDirectory(prefix="asm-recent-") as tmp:
        open(os.path.join(tmp, "a.aii"), "w", encoding="ascii", newline="\n").write(SRC)
        r = subprocess.run([a.asmiigs, "a.aii", "-o", "a.omf"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        r = subprocess.run([a.linkiigs, "a.omf", "--format", "binary", "-o", "a.bin"], cwd=tmp,
                           capture_output=True, text=True)
        p = os.path.join(tmp, "a.bin")
        img = open(p, "rb").read() if os.path.isfile(p) else b""
        check("links", r.returncode == 0 and bool(img), (r.stdout + r.stderr).strip()[-200:])
        check("image: P (4) + Q (4) + table (4) = 12 bytes", len(img) == 12, img.hex())
        w = lambda o: int.from_bytes(img[o:o + 2], "little") if len(img) >= o + 2 else None
        check("lda tbl addresses the table (8)", img[:1] == b"\xAD" and w(1) == 8, img.hex())
        check("lda tbl.first addresses the first word (8)", img[4:5] == b"\xAD" and w(5) == 8, img.hex())
        check("table words are P (0) and P+2 (2)", w(8) == 0 and w(10) == 2, img.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
