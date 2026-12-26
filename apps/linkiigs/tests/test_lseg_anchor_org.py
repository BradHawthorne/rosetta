#!/usr/bin/env python3
"""A load segment without `-org` takes the ORG its inputs give.  Ledger LNK-58.

GS.OS/MakeFiles/make.os builds the System Loader with

    LinkIIGS -x GSHeader.obj Loader.obj GSFooter.obj -o Loader.S16
    MakeBinIIGS Loader.S16 -o Loader.bin

GSHeader.a opens segment `Loader` with `zloader_header PROC ORG zloader_org-header_length`
($01A5D0).  linkiigs wrote the `Loader` load segment with ORG 0, so MakeBinIIGS resolved it at
0: the header's `DC.W zloader_end-zloader_org` read $6F55 and every table entry was an offset.
Apple's GS.OS holds the Loader resolved at $01A5D0 ($1525, $01A8B2, ...).

The group's anchor (LNK-56) is its first ORG'd input's ORG less that input's offset; the load
segment's ORG is the anchor.  Relocation values stay segment-relative (GSOS61-43).

Checks:
  * `-lseg A` of H (ORG $1000) and a plain PROC: segment A has ORG $1000;
  * `-lseg B` of a 2-byte plain PROC, then H2 (ORG $2002): segment B has ORG $2000;
  * `-lseg C` of plain PROCs only: ORG 0, relocatable as before;
  * `-org` still wins: `-lseg A -org $3000` gives ORG $3000;
  * the shape of make.os's Loader link, `-x --loadname-segments` (what mpwmake passes for MPW
    LinkIIGS, LNK-38) of a header object whose SEG 'LDR' and SEG 'LC' open with PROCs at
    ORG $1000 and $5000, then a body object: LDR has ORG $1000, LC $5000.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        MACHINE M65816\n"
       "H       PROC    ORG $1000\n"
       "        DC.W    $1111\n"
       "        ENDP\n"
       "P       PROC\n"
       "        DC.B    $22\n"
       "        ENDP\n"
       "Q       PROC\n"
       "        DC.W    $3333\n"
       "        ENDP\n"
       "H2      PROC    ORG $2002\n"
       "        DC.B    $44\n"
       "        ENDP\n"
       "        END\n")

# make.os's Loader link: no -lseg, one load segment per LOADNAME (LNK-38), a header object
# whose segments open with ORG'd PROCs (GSHeader.a) and a body object (Loader.a).
HDRSRC = ("        MACHINE M65816\n"
          "        SEG     'LDR'\n"
          "HDR     PROC    ORG $1000\n"
          "        DC.W    $1111\n"
          "        ENDP\n"
          "        SEG     'LC'\n"
          "LHDR    PROC    ORG $5000\n"
          "        DC.W    $5555\n"
          "        ENDP\n"
          "        END\n")
BODYSRC = ("        MACHINE M65816\n"
           "        SEG     'LDR'\n"
           "CODE    PROC\n"
           "        DC.B    $22\n"
           "        ENDP\n"
           "        SEG     'LC'\n"
           "LCODE   PROC\n"
           "        DC.W    $3333\n"
           "        ENDP\n"
           "        END\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def orgs(data: bytes) -> dict[str, int]:
    out, pos = {}, 0
    while pos + 0x2C <= len(data):
        bytecnt = struct.unpack_from("<I", data, pos)[0]
        if bytecnt == 0:
            break
        org = struct.unpack_from("<I", data, pos + 0x18)[0]
        dispname = struct.unpack_from("<H", data, pos + 0x28)[0]
        n = data[pos + dispname + 10]
        out[data[pos + dispname + 11:pos + dispname + 11 + n].decode("latin-1")] = org
        pos += bytecnt
    return out


def link(lnk: str, tmp: Path, out: str, *args: str) -> dict[str, int]:
    r = subprocess.run([lnk, "-o", out, *args], cwd=tmp, capture_output=True, text=True)
    if r.returncode != 0:
        print("    link output: " + (r.stdout + r.stderr).strip()[-300:])
        return {}
    return orgs((tmp / out).read_bytes())


def assemble(asm: str, tmp: Path, name: str, src: str) -> None:
    (tmp / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
    r = subprocess.run([asm, f"{name}.aii", "-o", f"{name}.obj"], cwd=tmp,
                       capture_output=True, text=True)
    check(f"assembles {name}.aii", r.returncode == 0, (r.stdout + r.stderr)[-200:])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-anchor-") as t:
        tmp = Path(t)
        assemble(asm, tmp, "g", SRC)
        assemble(asm, tmp, "h", HDRSRC)
        assemble(asm, tmp, "b", BODYSRC)
        got = link(lnk, tmp, "a.lnk", "-lseg", "A", "g.obj(H)", "g.obj(P)",
                   "-lseg", "B", "g.obj(Q)", "g.obj(H2)",
                   "-lseg", "C", "g.obj(P)", "g.obj(Q)")
        check("A: first input ORG $1000 gives ORG $1000", got.get("A") == 0x1000, repr(got))
        check("B: ORG $2002 at offset 2 gives ORG $2000", got.get("B") == 0x2000, repr(got))
        check("C: no ORG'd input stays relocatable", got.get("C") == 0, repr(got))
        got = link(lnk, tmp, "o.lnk", "-lseg", "A", "-org", "$3000", "g.obj(H)", "g.obj(P)")
        check("-org $3000 still wins", got.get("A") == 0x3000, repr(got))
        got = link(lnk, tmp, "x.lnk", "-x", "--loadname-segments", "h.obj", "b.obj")
        check("-x --loadname-segments: LDR takes ORG $1000, LC $5000",
              got.get("LDR") == 0x1000 and got.get("LC") == 0x5000, repr(got))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
