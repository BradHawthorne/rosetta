#!/usr/bin/env python3
"""An input segment holding only equates does not give the load segment its kind.  Ledger LNK-48.

LNK-28: a load segment with no KIND of its own takes the kind of its first input
segment that places bytes.  asmiigs puts a file's exported equates (`export
max_cmd:equ` / `max_cmd equ next-first`, GEQU records) in the implicit ~MAIN
segment, kind $0000, which places no bytes.  ~MAIN counted because it holds
symbols, so the AppleShare FST's main segment was $0000.  Apple's
APPLESHARE.FST (Disk_4 SYSTEM/FSTS) has $4000, the kind of header.o's first
PROC; header.o's ~MAIN holds only the GEQUs max_cmd and max_sys.

Checks:
  - fixture: the object's ~MAIN ($0000) holds a GEQU and no code; main is $4000;
  - linked with no -lseg, and with `-lseg gen`: kind $4000;
  - code at file scope beside the equate (a ~MAIN that places bytes) still
    gives $0000 (LNK-28 unchanged).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []

EQU = ("\t\tMACHINE\tM65816\n\t\texport\tK:equ\nK\t\tequ\t5\n"
       "main\t\tPROC\n\t\tLDA\t#K\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
EQU_CODE = ("\t\tMACHINE\tM65816\n\t\texport\tK:equ\nK\t\tequ\t5\n\t\tNOP\n"
            "main\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n")


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def kinds(path: Path) -> list[tuple[str, int]]:
    d, out, pos = path.read_bytes(), [], 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        kind = struct.unpack_from("<H", d, pos + 20)[0]
        dn = struct.unpack_from("<H", d, pos + 40)[0]
        n = pos + dn + 10
        out.append((d[n + 1:n + 1 + d[n]].decode("latin-1"), kind))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-kindequ-") as t:
        tmp = Path(t)

        def obj(name: str, src: str) -> Path:
            s, o = tmp / f"{name}.aii", tmp / f"{name}.obj"
            s.write_text(src, encoding="ascii", newline="\n")
            subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
            return o

        def link(o: Path, *flags: str) -> list[tuple[str, int]]:
            out = tmp / "t.Load"
            out.unlink(missing_ok=True)
            r = subprocess.run([lnk, "-x", *flags, str(o), "-o", str(out)], capture_output=True,
                               text=True, timeout=60)
            return kinds(out) if r.returncode == 0 and out.exists() else [("rc%d" % r.returncode, -1)]

        e = obj("e", EQU)
        dump = subprocess.run([a.dumpiigs, str(e)], capture_output=True, text=True).stdout
        main_part = dump.split("segment 1")[0]
        check("fixture: ~MAIN $0000 holds the GEQU K and no code; main is $4000",
              kinds(e)[:2] == [("~MAIN", 0x0000), ("main", 0x4000)] and "GEQU" in main_part
              and "CONST" not in main_part, f"{kinds(e)} {main_part.strip()[-160:]}")
        got = link(e)
        check("no -lseg: kind $4000 (the equates-only ~MAIN places nothing)",
              got[:1] and got[0][1] == 0x4000, got)
        got = link(e, "-lseg", "gen")
        check("-lseg gen: kind $4000", got == [("gen", 0x4000)], got)
        c = obj("c", EQU_CODE)
        got = link(c, "-lseg", "gen")
        check("code at file scope beside the equate: kind $0000", got == [("gen", 0x0000)], got)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
