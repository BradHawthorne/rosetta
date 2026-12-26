#!/usr/bin/env python3
"""A single INTERSEG site in a load file linked at 0 holds zero.  Ledger LNK-38.

The System Loader overwrites an INTERSEG site with the target's load address
(shifted), so what the file holds there is never loaded.  MPW LinkIIGS 6.0.1
writes zero: every one of the 438 single cINTERSEG/INTERSEG sites in Apple's
shipped load files holds 0 (319 four-byte, 97 shift -8, 18 one-byte shift -16
...), TOOL016's two `ldx #>label` sites into StatText and Pics among them.
linkiigs wrote the target's flat link-time address, shifted (`$30` and `$35`
in TOOL016), so the ControlMgr makefile's Tool016 differed in two bytes.
SUPER sites keep the displacement the loader adds (LNK-30/32); an image linked
at a base (--base) keeps its resolved fields (LNK-29's rule).

Checks (FIRST: `lda #>helper`, `dc.l helper`; SECOND holds helper at +$110,
so the flat address shifted is non-zero):
  - both sites are single INTERSEG records into SECOND+$0110;
  - both fields hold zero.
The loader ignores the field (lib65816 sim.c resolves the record's target), so
linkiigs_expressload_interseg's simulator run covers what loads.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

MAIN = """ MACHINE 65816
 LONGA ON
 LONGI ON
Main PROC
 IMPORT helper
 LDA #>helper
 RTL
 DC.L helper
 ENDP
"""
HELPER = """ MACHINE 65816
HelperSeg PROC
 DS 256
 DS 16
 EXPORT helper
helper ANOP
 RTL
 ENDP
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_segment(path: Path):
    """(LCONST bytes, [(size, shift, off, segnum, segoff)]) of the file's first segment."""
    d = path.read_bytes()
    i, end = struct.unpack_from("<H", d, 0x2A)[0], struct.unpack_from("<I", d, 0)[0]
    data, sites = b"", []
    while i < end and d[i] != 0:
        op = d[i]
        if op == 0xF2:
            n = struct.unpack_from("<I", d, i + 1)[0]
            data += d[i + 5:i + 5 + n]
            i += 5 + n
        elif op == 0xF6:
            sites.append(struct.unpack_from("<BbHBH", d, i + 1))
            i += 8
        elif op == 0xE3:
            sz, sh, off, _fn, sn, so = struct.unpack_from("<BbIHHI", d, i + 1)
            sites.append((sz, sh, off, sn, so))
            i += 15
        elif op == 0xF7:
            i += 5 + struct.unpack_from("<I", d, i + 1)[0]
        else:
            i += {0xF5: 7, 0xE2: 11}.get(op, len(d))
    return data, sites


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk38-") as tmp:
        cwd = Path(tmp)
        for n, src in (("main", MAIN), ("helper", HELPER)):
            (cwd / f"{n}.s").write_text(src, encoding="ascii", newline="\n")
            subprocess.run([str(a.asmiigs.resolve()), f"{n}.s", "-o", f"{n}.omf"], cwd=cwd, capture_output=True)
        r = subprocess.run([str(a.linkiigs.resolve()), "--load-file", "-lseg", "FIRST", "main.omf",
                            "-lseg", "SECOND", "helper.omf", "-o", "image.s16"],
                           cwd=cwd, capture_output=True, text=True, timeout=120)
        img = cwd / "image.s16"
        if not img.exists():
            check("the link succeeds", False, (r.stdout + r.stderr).strip()[-200:])
            print(f"\n{len(failures)} failure(s)")
            return 1
        data, sites = first_segment(img)
        shapes = sorted((sz, sh, sn, so) for sz, sh, _off, sn, so in sites)
        check("two single INTERSEG sites into SECOND+$0110 (2-byte shift -8, 4-byte)",
              shapes == [(2, -8, 2, 0x110), (4, 0, 2, 0x110)], sites)
        fields = [int.from_bytes(data[off:off + sz], "little") for sz, _sh, off, _sn, _so in sites]
        check("both fields hold zero, as MPW LinkIIGS writes them", fields == [0] * len(sites) and fields,
              [hex(f) for f in fields])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
