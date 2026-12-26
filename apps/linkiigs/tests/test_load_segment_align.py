#!/usr/bin/env python3
"""A load segment's ALIGN is the largest ALIGN of its input segments.  Ledger LNK-49.

GS.OS/Drivers/AppleDisk5.25 page-aligns its Disk II modules (`rdadr16 PROC
align 256`, asmiigs ASM-155).  Apple's APPLEDISK5.25 (Disk_1 SYSTEM/DRIVERS)
places them on pages AND gives its load segment `main` ALIGN $100 (the header,
and its copy in the ~ExpressLoad table), so the loader keeps those pages.
linkiigs placed the modules but wrote ALIGN 0: the file matched Apple's but for
those two bytes.

Checks: an object of `first PROC` + `second PROC align 256` links to a load
segment with ALIGN $100, by default and under `-lseg gen`, with second at $100
in both; linked to ExpressLoad (the GS/OS driver form), the body segment's header and
its ~ExpressLoad entry carry $100 too; without the align, ALIGN stays 0.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ALIGNED = ("\t\tMACHINE\tM65816\nfirst\t\tPROC\n\t\tLDA\t#1\n\t\tRTL\n\t\tENDP\n"
           "second\t\tPROC\talign 256\n\t\tLDA\t#2\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
PLAIN = ALIGNED.replace("\talign 256", "")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def load_segs(d: bytes) -> list[tuple[str, int, bytes]]:
    """(name, ALIGN, memory image) for each segment of a load file."""
    out, pos = [], 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        align = struct.unpack_from("<I", d, pos + 28)[0]
        dn = struct.unpack_from("<H", d, pos + 40)[0]
        n = pos + dn + 10
        name = d[n + 1:n + 1 + d[n]].decode("latin-1")
        p, img = pos + struct.unpack_from("<H", d, pos + 42)[0], bytearray()
        while p < pos + bc:
            op = d[p]
            if op == 0:
                break
            if op <= 0xDF:
                img += d[p + 1:p + 1 + op]; p += 1 + op
            elif op == 0xF2:
                k = struct.unpack_from("<I", d, p + 1)[0]; img += d[p + 5:p + 5 + k]; p += 5 + k
            elif op == 0xF1:
                img += bytes(struct.unpack_from("<I", d, p + 1)[0]); p += 5
            elif op == 0xE6:
                p += 2 + d[p + 1] + 4
            else:
                break
        out.append((name, align, bytes(img)))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-align-") as t:
        tmp = Path(t)

        def build(src: str, *flags: str) -> list[tuple[str, int, bytes]]:
            s, o, out = tmp / "t.aii", tmp / "t.obj", tmp / "t.Load"
            for f in (o, out):
                f.unlink(missing_ok=True)
            s.write_text(src, encoding="ascii", newline="\n")
            subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
            r = subprocess.run([lnk, *flags, str(o), "-o", str(out)], capture_output=True, text=True,
                               timeout=60)
            return load_segs(out.read_bytes()) if r.returncode == 0 and out.exists() else []

        for flags, label in ((("-x",), "-x"), (("-x", "-lseg", "gen"), "-x -lseg gen")):
            segs = build(ALIGNED, *flags)
            first = segs[0] if segs else ("", -1, b"")
            check(f"{label}: load segment ALIGN $100", first[1] == 0x100, f"{first[0]} {first[1]:#x}")
            check(f"{label}: second at $100", first[2][0x100:0x104] == bytes.fromhex("a902006b"),
                  first[2][:8].hex() + " .. " + first[2][0x100:0x104].hex())
        segs = build(ALIGNED, "-E")   # ExpressLoad (as mpwmake links make.ad5.25): the body segment's header and its ~ExpressLoad entry
        main = [s for s in segs if s[0] != "~ExpressLoad"]
        el = [s for s in segs if s[0] == "~ExpressLoad"]
        check("ExpressLoad: main ALIGN $100", bool(main) and main[0][1] == 0x100, [(s[0], s[1]) for s in segs])
        check("ExpressLoad: the ~ExpressLoad entry carries Align $100",
              bool(el) and bytes.fromhex("000100000000") in el[0][2], el[0][2].hex() if el else "")
        segs = build(PLAIN, "-x")
        check("no align: load segment ALIGN 0", bool(segs) and segs[0][1] == 0, segs[0][1] if segs else "")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
