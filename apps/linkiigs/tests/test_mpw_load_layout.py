#!/usr/bin/env python3
"""A load file is laid out as MPW LinkIIGS writes it.  Ledger LNK-29.

Apple's network.Load (`linkiigs -x -lseg:$1000 network ...` in NetworkCDEV's makefile)
differed from ours, linked with -apw from the same objects, in four places only:
  - LOADNAME: 10 zero bytes (we wrote 10 spaces, as an object has);
  - header +$16: 0 (we wrote Rosetta's CPU tag, which belongs in objects);
  - record order: LCONST, the single cRELOC records, then SUPER (we wrote SUPER first);
  - a cRELOC site holds the record's value unshifted: the bank-byte site of
    `PEA #^label` holds label's offset, as ReqProc.Load and network.Load do (we wrote 0).
None changes what the System Loader loads: it overwrites a cRELOC site and adds only at
SUPER sites.  With these, network.Load links byte-identical to Apple's.  An image linked
at a base (--base) keeps its base-relative site bytes (dumpiigs_expr_framing pins that).

LNK-36: network.Load, like every load file built in the GS/OS tree, comes from an older
LinkIIGS than the 6.0.1 release.  The release packs a lone own-segment bank-byte site as
a one-site SUPER $19+segnum: the tree's A.U.G/Installer/Installer StartUp segment has that
site as a cRELOC, the shipped INSTALLER's has it in SUPER $1F.  Rosetta follows the
release (LNK-32, LNK-36), so the single record here is a shift -8 site (`LDA #>dat`),
which no SUPER subtype holds; network.Load's bank-byte site now packs.

Checks (`-x -apw -lseg gen` on a PROC with one shift -8 site and three SUPER-packed sites):
  - the record sequence is LCONST cRELOC SUPER END;
  - the cRELOC site holds the record's value;
  - LOADNAME is zero and header +$16 is 0;
  - the SUPER sites still hold the displacement the loader adds;
  - a relinkable output (`-x`, no -apw) keeps the space-padded LOADNAME.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []

SRC = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\nmain\t\tPROC\n"
       "\t\tLDA\t#>dat\n\t\tPEA\t#dat\n\t\tLDA\tdat\n\t\tLDA\tdat+2\n\t\tRTL\n"
       "dat\t\tDC.W\t1,2\n\t\tENDP\n\t\tEND\n")


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segment(path: Path) -> dict:
    """The first segment that has an LCONST: header fields, records, image, sites."""
    d, pos = path.read_bytes(), 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        dn, dd = struct.unpack_from("<HH", d, pos + 0x28)
        seg = {"u16": struct.unpack_from("<H", d, pos + 0x16)[0],
               "loadname": d[pos + dn:pos + dn + 10], "recs": [], "image": b"",
               "creloc": [], "super": []}
        p, end = pos + dd, pos + bc
        while p < end:
            op = d[p]
            if op == 0:
                seg["recs"].append("END")
                break
            if op == 0xF2:
                n = struct.unpack_from("<I", d, p + 1)[0]
                seg["image"] = d[p + 5:p + 5 + n]
                seg["recs"].append("LCONST")
                p += 5 + n
            elif op == 0xF5:
                seg["creloc"].append((d[p + 1], d[p + 2]) + struct.unpack_from("<HH", d, p + 3))
                seg["recs"].append("cRELOC")
                p += 7
            elif op == 0xF7:
                n = struct.unpack_from("<I", d, p + 1)[0]
                seg["super"].append(d[p + 5:p + 5 + n])
                seg["recs"].append("SUPER")
                p += 5 + n
            else:
                seg["recs"].append("?%02X" % op)
                break
        if seg["image"]:
            return seg
        pos += bc
    return {}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-layout-") as t:
        tmp = Path(t)
        s, o = tmp / "r.aii", tmp / "r.obj"
        s.write_text(SRC, encoding="ascii", newline="\n")
        subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)

        def link(*flags: str) -> dict:
            out = tmp / "r.Load"
            out.unlink(missing_ok=True)
            r = subprocess.run([lnk, "-x", *flags, "-lseg", "gen", str(o), "-o", str(out)],
                               capture_output=True, text=True, timeout=60)
            return segment(out) if r.returncode == 0 and out.exists() else {}

        g = link("-apw")
        check("-apw links", bool(g))
        if g:
            check("records: LCONST, single cRELOC, then SUPER",
                  g["recs"] == ["LCONST", "cRELOC", "SUPER", "END"], g["recs"])
            ok = len(g["creloc"]) == 1
            if ok:
                size, shift, off, val = g["creloc"][0]
                site = int.from_bytes(g["image"][off:off + size], "little")
                ok = shift == 0xF8 and val == 0x000D and site == val
            check("the shift -8 cRELOC site holds the record's value ($000D)", ok, g["creloc"])
            check("LOADNAME is 10 zero bytes", g["loadname"] == bytes(10), g["loadname"])
            check("header +$16 is 0", g["u16"] == 0, hex(g["u16"]))
            img = g["image"]
            sup = [img[x:x + 2] for x in (4, 7, 10)]
            check("SUPER sites hold the displacement (dat, dat, dat+2)",
                  sup == [b"\x0d\x00", b"\x0d\x00", b"\x0f\x00"], sup)
        out = tmp / "r.Load"
        out.unlink(missing_ok=True)
        subprocess.run([lnk, "-x", "-lseg", "gen", str(o), "-o", str(out)],
                       capture_output=True, text=True, timeout=60)
        d = out.read_bytes() if out.exists() else b""
        dn = struct.unpack_from("<H", d, 0x28)[0] if len(d) >= 0x2C else 0
        check("relinkable output (no -apw) keeps the space-padded LOADNAME",
              len(d) >= dn + 10 and d[dn:dn + 10] == b" " * 10, d[dn:dn + 10])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
