#!/usr/bin/env python3
"""A library member's RELEXPR to a private name of its own file.  Ledger LNK-51.

Oracle: Apple's A.U.G/Installer/Objects/GSOString.lib (MakeLibIIGS output of
GString.lib).  MPW AsmIIGS wrote GStrCompare's `brl GStrCompareNoCase1` as a
RELEXPR naming GSTRCOMPARENOCASE1, a private GLOBAL (ENTRY, ASM-124) at $0C in
segment GSTRCOMPARENOCASE.  The dictionary indexes it as private, file 1.
linkiigs looked a library name up among public entries only: "Undefined
symbol 'GSTRCOMPARENOCASE1'".

Checks, linking a caller of GStrCompare against Apple's library:
  * default order: it links; GSTRCOMPARENOCASE is pulled right after
    GSTRCOMPARE, as LNK-40 pulls an INTERSEG target; the BRL lands on
    GSTRCOMPARENOCASE+$0C;
  * --mpw-library-order: it links and the BRL lands.  The segment order
    there is LNK-41's bucket scan; Apple's INSTALLER (Disk_1, GSTRCOMPARENOCASE
    after MIN) is its oracle, held by the makefile sweep.
"""
from __future__ import annotations

import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CALLER = ("\t\tMACHINE\tM65816\nMain\t\tPROC\tEXPORT\n\t\tIMPORT\tGStrCompare\n"
          "\t\tJSL\tGStrCompare\n\t\tRTL\n\t\tENDP\n\t\tEND\n")
MAP_ROW = re.compile(r"^(\S+)\s+\$[0-9A-F]{2}\s+\$([0-9A-F]{8})\s+\$([0-9A-F]{8})", re.M)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def image(d: bytes) -> bytes:
    """The memory image of a single-segment load file."""
    if len(d) < 44:
        return b""
    p, img = struct.unpack_from("<H", d, 42)[0], bytearray()
    end = struct.unpack_from("<I", d, 0)[0]
    while p < end and d[p]:
        op = d[p]
        if op <= 0xDF:
            img += d[p + 1:p + 1 + op]; p += 1 + op
        elif op == 0xF2:
            k = struct.unpack_from("<I", d, p + 1)[0]; img += d[p + 5:p + 5 + k]; p += 5 + k
        elif op == 0xE6:
            p += 2 + d[p + 1] + 4
        else:
            break
    return bytes(img)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--gsos-src", default=os.environ.get("GSOS_SRC") or str(
        Path(__file__).resolve().parents[3] / "external" / "GSOS_6.0.1_source"))
    a = ap.parse_args()
    lib = Path(a.gsos_src) / "A.U.G" / "Installer" / "Objects" / "GSOString.lib"
    if not lib.is_file():
        print(f"SKIP: Apple's GSOString.lib not found at {lib}")
        return 77
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-libpriv-") as t:
        tmp = Path(t)
        (tmp / "c.aii").write_text(CALLER, encoding="ascii", newline="\n")
        subprocess.run([asm, "c.aii", "-o", "c.obj"], cwd=tmp, capture_output=True, timeout=60)
        for mode, flags in (("default", []), ("mpw", ["--mpw-library-order"])):
            out = tmp / "app"
            if out.exists():
                out.unlink()
            r = subprocess.run([lnk, *flags, "-x", "c.obj", "-L", str(lib.parent), "-l", lib.name,
                                "-o", "app", "-m", "app.map"], cwd=tmp, capture_output=True,
                               text=True, timeout=120)
            linked = r.returncode == 0 and out.is_file()
            check(f"{mode}: links", linked, (r.stdout + r.stderr)[-240:])
            if not linked:
                continue
            rows = MAP_ROW.findall((tmp / "app.map").read_text(errors="replace"))
            names = [n.upper() for n, _, _ in rows]
            starts = {n.upper(): int(s, 16) for n, s, _ in rows}
            if mode == "default":
                i = names.index("GSTRCOMPARE") if "GSTRCOMPARE" in names else -1
                check("default: GSTRCOMPARENOCASE is right after GSTRCOMPARE",
                      0 <= i < len(names) - 1 and names[i + 1] == "GSTRCOMPARENOCASE", str(names))
            img = image(out.read_bytes())
            gc, gnc = starts.get("GSTRCOMPARE", -1), starts.get("GSTRCOMPARENOCASE", -1)
            brl = img.find(b"\x82", gc) if gc >= 0 else -1
            lands = (brl + 3 + struct.unpack_from("<h", img, brl + 1)[0]
                     if 0 <= brl < len(img) - 2 else -1)
            check(f"{mode}: the BRL lands on GSTRCOMPARENOCASE+$0C (GSTRCOMPARENOCASE1)",
                  gnc >= 0 and lands == gnc + 0x0C, f"{lands:#x} vs {gnc + 0x0C:#x}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
