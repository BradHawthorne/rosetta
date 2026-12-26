#!/usr/bin/env python3
"""`name RECORD IMPORT`: the fields are offsets from another module's storage.  Ledger ASM-148.

GS.OS/FSTs/AppleShare/Src/Flush.aii (and Write.aii) describe a parameter block
that Data.aii defines with `SPWrite record export / ds tSPWrite / endr`:

    SPWrite     record  import
                ds.w    1
    Result      ds.w    1
                ...
    WrtBufLen   ds.w    1
                endr
                ...
                sta     SPWrite.WrtBufLen

asmiigs read `import` as an (undefined, so zero) origin and built an offset
template, so the store was direct page `85 0F`.  Apple's APPLESHARE.FST has
`8D 3B 45`: absolute, at SPWrite + $0F, relocated.

Checks (object of P alone, then linked with a module that exports SPWrite):
  - `sta SPWrite.WrtBufLen` is absolute `8D 04 00` and its expression names
    SPWrite (the first dumpiigs PushLabel);
  - `lda #SPWrite.WrtBufLen-SPWrite` stays the constant 4 (A9 04 00);
  - linked after a 6-byte module Q that exports `SPWrite record export / ds.b 8`,
    the store addresses Q's storage + 4 (operand $0000 + 6 + 4 = $000A);
  - the import record emits no bytes (P is 6 bytes: sta + lda).
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

T = "\t"
P_SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "SPWrite" + T + T + "record" + T + "import",
    T + T + "ds.w" + T + "1",
    "Result" + T + T + "ds.w" + T + "1",
    "WrtBufLen" + T + "ds.w" + T + "1",
    T + T + "endr",
    "P" + T + T + "PROC" + T + "EXPORT",
    T + T + "sta" + T + "SPWrite.WrtBufLen",
    T + T + "lda" + T + "#SPWrite.WrtBufLen-SPWrite",
    T + T + "ENDP", T + T + "END", ""])
Q_SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "Q" + T + T + "PROC" + T + "EXPORT",
    T + T + "dc.w" + T + "1,2,3",
    T + T + "ENDP",
    "SPWrite" + T + T + "record" + T + "export",
    T + T + "ds.b" + T + "8",
    T + T + "endr",
    T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-recimp-") as tmp:
        for n, s in (("p.aii", P_SRC), ("q.aii", Q_SRC)):
            open(os.path.join(tmp, n), "w", encoding="ascii", newline="\n").write(s)
        r = subprocess.run([a.asmiigs, "p.aii", "-o", "p.o", "-l", "p.lst"], cwd=tmp, capture_output=True, text=True)
        check("p assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        r = subprocess.run([a.asmiigs, "q.aii", "-o", "q.o"], cwd=tmp, capture_output=True, text=True)
        check("q assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        lst = open(os.path.join(tmp, "p.lst"), encoding="latin-1").read() \
            if os.path.isfile(os.path.join(tmp, "p.lst")) else ""
        ops = re.findall(r"^\s*\d+\s+[0-9A-F]{6}\s+((?:[0-9A-F]{2} )+)\s*\t\t(sta|lda)\t", lst, re.M)
        got = [(m, b.strip()) for b, m in ops]
        check("sta SPWrite.WrtBufLen is absolute 8D 04 00", got[:1] == [("sta", "8D 04 00")], str(got))
        check("lda #SPWrite.WrtBufLen-SPWrite is A9 04 00", got[1:2] == [("lda", "A9 04 00")], str(got))
        d = subprocess.run([a.dumpiigs, os.path.join(tmp, "p.o")], capture_output=True, text=True)
        labels = re.findall(r"PushLabel\s+\(\$83\)\s+label=(\S+)", d.stdout)
        check("the store's expression names SPWrite", labels[:1] == ["SPWrite"], str(labels))
        r = subprocess.run([a.linkiigs, "q.o", "p.o", "--format", "binary", "-o", "a.bin"], cwd=tmp,
                           capture_output=True, text=True)
        check("links with the exporting module", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        p = os.path.join(tmp, "a.bin")
        img = open(p, "rb").read() if os.path.isfile(p) else b""
        print("    image", img.hex(" "))
        # Q: 6 bytes code, then SPWrite storage 8 bytes, then P
        i = img.find(b"\x8D")
        check("the store addresses Q's SPWrite storage + 4 ($000A)",
              i >= 0 and img[i:i + 3] == bytes([0x8D, 0x0A, 0x00]), img[i:i + 3].hex() if i >= 0 else "none")
        check("P emits 6 bytes (no storage from the import record)", len(img) == 6 + 8 + 6, str(len(img)))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
