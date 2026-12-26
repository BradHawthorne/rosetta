#!/usr/bin/env python3
"""A 2-byte cross-segment word after a $82 byte is an address.  Ledger LNK-52.

GSOS61-36 had the linker read a 2-byte INTERSEG whose preceding byte is $82
(BRL) as a branch displacement: it wrote target - (field + 2) and dropped the
relocation.  asmiigs wrote cross-segment BRLs that way.  Since ASM-156 a BRL
into another segment is a RELEXPR, as MPW AsmIIGS writes it, so the sniff only
misreads data.  Apple's HFS.FST has such a table: `DC.W
i_devname+offset2+terminate_flag` ($8219) then `DC.W ih_ref_num`, an INTERSEG
to segment 15 offset $19.  Apple's file holds the address and its relocation.
Linked with the sniff we wrote $0381, dropped the record, and came out a byte
short.

Checks, for `DC.B $82` then `DC.W Far` (Far in another segment), linked -x:
  * the word is Far's offset in the load segment;
  * a 2-byte relocation record sits on it, pointing at Far;
  * a real BRL into the other segment still lands (the RELEXPR path).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("\t\tMACHINE\tM65816\n"
       "First\t\tPROC\tEXPORT\n"
       "\t\tDC.B\t$82\n"
       "\t\tDC.W\tFar\n"
       "\t\tBRL\tFar\n"
       "\t\tENDP\n"
       "Far\t\tPROC\tEXPORT\n"
       "\t\tRTL\n"
       "\t\tENDP\n"
       "\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_segment(d: bytes) -> tuple[bytes, list[tuple[int, int, int, int]]]:
    """Memory image and (size, shift, offset, value) relocations of segment 1."""
    p, img, rel = struct.unpack_from("<H", d, 42)[0], bytearray(), []
    end = struct.unpack_from("<I", d, 0)[0]
    while p < end and d[p]:
        op = d[p]
        if op <= 0xDF:
            img += d[p + 1:p + 1 + op]; p += 1 + op
        elif op == 0xF2:
            k = struct.unpack_from("<I", d, p + 1)[0]; img += d[p + 5:p + 5 + k]; p += 5 + k
        elif op == 0xE2:
            sz, sh = d[p + 1], d[p + 2]
            off, val = struct.unpack_from("<II", d, p + 3)
            rel.append((sz, sh, off, val)); p += 11
        elif op == 0xF5:
            sz, sh = d[p + 1], d[p + 2]
            off, val = struct.unpack_from("<HH", d, p + 3)
            rel.append((sz, sh, off, val)); p += 7
        elif op == 0xE6:     # GLOBAL: name, length(2), type, private
            p += 2 + d[p + 1] + 4
        else:
            break
    return bytes(img), rel


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-word82-") as t:
        tmp = Path(t)
        (tmp / "w.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "w.aii", "-o", "w.obj"], cwd=tmp, capture_output=True,
                           text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])
        r = subprocess.run([lnk, "-x", "w.obj", "-o", "w"], cwd=tmp, capture_output=True,
                           text=True, timeout=60)
        out = tmp / "w"
        check("links", r.returncode == 0 and out.is_file(), (r.stdout + r.stderr)[-200:])
        if failures:
            print(f"\n{len(failures)} failure(s)")
            return 1
        img, rel = first_segment(out.read_bytes())
        far = 6          # First: $82, word, brl (3 bytes); Far follows
        word = struct.unpack_from("<H", img, 1)[0] if len(img) >= 3 else -1
        check("the word is Far's address", word == far, f"{word:#06x} vs {far:#06x} image {img.hex()}")
        check("a 2-byte relocation sits on the word, at Far",
              (2, 0, 1, far) in rel, str(rel))
        lands = 6 + struct.unpack_from("<h", img, 4)[0] if len(img) >= 6 else -1
        check("the BRL lands on Far", img[3:4] == b"\x82" and lands == far, f"{lands:#x}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
