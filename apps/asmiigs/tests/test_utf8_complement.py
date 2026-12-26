#!/usr/bin/env python3
"""The one's complement operator `≈` in a UTF-8 file.  Ledger ASM-133.

GS.OS/FSTs/ProDOS/ProDOS.FST:208 `dirEntry_clean equ ≈dirEntry_dirty ;'≈' is the
assembler's one's complement operator`, used at :5821 `lda #dirEntry_clean`.  Apple's
sources are Mac Roman, where `≈` is the byte $C5, and asmiigs complements it (Disk_1
SYSTEM/FSTS/PRO.FST has `A9 F7 FF` there).  A copy re-saved as UTF-8 spells it
E2 89 88; asmiigs read that as part of an unknown name and assembled `A9 00 00`
(reported by the gsos601 session, whose source tree is UTF-8).  ASM-35 already
accepts the UTF-8 spellings of the Mac Roman relational operators, so both encodings
of one source assemble alike; `≈` was left out.

Checks:
  - the Mac Roman file assembles `lda #≈Dirty` and `lda #≈$0001` as A9 F7 FF and A9 FE FF;
  - the UTF-8 spelling of the same source gives the same object.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

TEXT = ("Dirty\t\tequ\t$0008\n"
        "Clean\t\tequ\t≈Dirty\t;'≈' is the assembler's one's complement operator\n"
        "\t\tMACHINE\tM65816\n"
        "\t\tLONGA\tON\n"
        "Code\t\tPROC\n"
        "\t\tlda\t#Clean\n"
        "\t\tlda\t#≈$0001\n"
        "\t\tENDP\n"
        "\t\tEND\n")
WANT = bytes.fromhex("a9f7ff a9feff")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    asm = os.path.abspath(a.asmiigs)
    objs = {}
    with tempfile.TemporaryDirectory(prefix="asm-utf8-not-") as tmp:
        for enc in ("mac_roman", "utf-8"):
            src = os.path.join(tmp, f"{enc}.aii")
            obj = os.path.join(tmp, f"{enc}.obj")
            with open(src, "wb") as f:
                f.write(TEXT.encode(enc))
            r = subprocess.run([asm, src, "-o", obj], capture_output=True, text=True)
            ok = r.returncode == 0 and os.path.isfile(obj)
            check(f"{enc}: assembles", ok, (r.stderr or r.stdout).strip()[-160:])
            objs[enc] = open(obj, "rb").read() if ok else b""
        mr = objs["mac_roman"]
        check("mac_roman: lda #Clean / lda #~$0001 are A9 F7 FF / A9 FE FF", WANT in mr,
              mr[-12:].hex())
        u8 = objs["utf-8"]
        check("utf-8: the same code", WANT in u8, u8[-12:].hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
