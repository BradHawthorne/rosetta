#!/usr/bin/env python3
"""A shifted single-record relocation's field holds the unshifted value.  Ledger LNK-33.

MPW LinkIIGS writes the record's value, unshifted and cut to the field size, into
every relocation site of a load file linked at 0 (LNK-29 measured this for cRELOC
in the plain load-file writer).  Apple's SYSTEM/TOOLS/TOOL027 (the Font Manager)
has `lda #^(cfEventHook+$80000000)` (fm.asm): a full RELOC ($E2) record, size 2,
shift -16, value $80001CBB, whose field holds $1CBB.  linkiigs wrote the shifted
value $8000 there, and its ExpressLoad writer applied the LNK-29 rewrite to no
record at all.  The loader overwrites the field, so this changes no loaded byte.

Checks, for `-E --load-file` and for `--load-file` alone, on a PROC whose
`LDA #^(t1+$80000000)` gets a full RELOC record:
  - the site is covered by one $E2 record, size 2, shift -16;
  - its field holds t1's offset (the unshifted value's low word).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = """\t\tMACHINE\tM65816
main\t\tPROC
\t\tLDA\t#^(t1+$80000000)
\t\tRTL
t1\t\tDC.W\t1
\t\tENDP
\t\tEND
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main_seg(path: Path) -> tuple[bytes, bytes]:
    d, pos = path.read_bytes(), 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0:
            break
        dn, dd = struct.unpack_from("<HH", d, pos + 0x28)
        n = pos + dn + 10
        if d[n + 1:n + 1 + d[n]].decode("latin-1") == "main":
            i = pos + dd
            ln = struct.unpack_from("<I", d, i + 1)[0]
            return d[i + 5:i + 5 + ln], d[i + 5 + ln:pos + bc]
        pos += bc
    return b"", b""


def e2_records(tail: bytes) -> list[tuple[int, int, int, int]]:
    out, i = [], 0
    while i < len(tail) and tail[i] != 0x00:
        op = tail[i]
        if op == 0xE2:
            sz, sh = tail[i + 1], tail[i + 2]
            off, val = struct.unpack_from("<II", tail, i + 3)
            out.append((sz, sh, off, val))
            i += 11
        elif op == 0xF5:
            i += 7
        elif op == 0xF6:
            i += 8
        elif op == 0xE3:
            i += 15
        elif op == 0xF7:
            i += 5 + struct.unpack_from("<I", tail, i + 1)[0]
        else:
            break
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-field-unshifted-") as t:
        tmp = Path(t)
        (tmp / "s.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "s.aii", "-o", "s.obj"], cwd=tmp, capture_output=True, text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stderr or "").strip()[-160:])
        for mode, flags in (("ExpressLoad", ["-E", "--load-file"]), ("plain load file", ["--load-file"])):
            out = tmp / f"s_{len(flags)}.Load"
            r = subprocess.run([lnk, *flags, "s.obj", "-o", out.name], cwd=tmp,
                               capture_output=True, text=True, timeout=60)
            img, tail = main_seg(out) if out.exists() else (b"", b"")
            check(f"{mode}: links", r.returncode == 0 and len(img) == 6, (r.stderr or "").strip()[-160:])
            recs = [x for x in e2_records(tail) if x[2] == 1]
            check(f"{mode}: the site has one RELOC record, size 2, shift -16, value $80000004",
                  recs == [(2, 0xF0, 1, 0x80000004)], recs)
            check(f"{mode}: the field holds the unshifted value's low word ($0004)",
                  img[1:3] == b"\x04\x00", img[1:3].hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
