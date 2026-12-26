#!/usr/bin/env python3
"""A load file's SUPER record packs even a single site.  Ledger LNK-36.

MPW LinkIIGS packs every relocation a SUPER subtype can hold, even a lone one.
Measured over Apple's shipped files: 54 SUPER records hold exactly one site
(subtypes 1, 2, 15..19, 21, 27..31, 33), and no segment has a single cRELOC
or cINTERSEG record that a SUPER subtype could have held.  liblink packed a
subtype only from 2 sites up (GSOS61-44), so a lone one stayed a single record
with the unpatched field.  Apple's SYSTEM/TOOLS/TOOL015 (Menu Manager), after
ASM-108 and LNK-35, differed from the rebuild only here: MainTool+$146
`JML dyncall` through the jump table is a SUPER INTERSEG1 with one site and
the field `12 00 03`; linkiigs wrote a cINTERSEG and left `49 3C 00`.

Checks, for `-E --load-file` and `--load-file`, on `-lseg A a.obj -lseg B b.obj` where
A has one `LDA #own` (RELOC2) and one `JML far` into B (3-byte INTERSEG):
  - A has no single cRELOC/cINTERSEG record;
  - A has a SUPER RELOC2 with one site and a SUPER INTERSEG1 with one site;
  - the JML field holds far's offset and B's segment number.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

A_SRC = ("\t\tMACHINE\tM65816\na\t\tPROC\n\t\tLDA\t#own\n\t\tJML\tfar\nown\t\tDC.W\t1\n\t\tENDP\n\t\tEND\n")
B_SRC = ("\t\tMACHINE\tM65816\nb\t\tPROC\n\t\tNOP\n\t\tNOP\n\t\tENTRY\tfar\nfar\t\tRTL\n\t\tENDP\n"
         "\t\tEXPORT\tfar\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def super_sites(body: bytes) -> int:
    i, n = 0, 0
    while i < len(body):
        c = body[i]
        if c & 0x80:
            i += 1
            continue
        n += c + 1
        i += 2 + c
    return n


def segments(path: Path):
    d, pos, out = path.read_bytes(), 0, []
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        segnum = struct.unpack_from("<H", d, pos + 0x22)[0]
        dn, dd = struct.unpack_from("<HH", d, pos + 0x28)
        n = pos + dn + 10
        name = d[n + 1:n + 1 + d[n]].decode("latin-1")
        seg = d[pos:pos + bc]
        i, image, singles, supers = dd, b"", [], []
        while i < len(seg) and seg[i] != 0:
            op = seg[i]
            if op == 0xF2:
                ln = struct.unpack_from("<I", seg, i + 1)[0]
                image = seg[i + 5:i + 5 + ln]
                i += 5 + ln
            elif op in (0xF5, 0xF6, 0xE2, 0xE3):
                singles.append(op)
                i += {0xF5: 7, 0xF6: 8, 0xE2: 11, 0xE3: 15}[op]
            elif op == 0xF7:
                ln = struct.unpack_from("<I", seg, i + 1)[0]
                supers.append((seg[i + 5], super_sites(seg[i + 6:i + 5 + ln])))
                i += 5 + ln
            else:
                break
        out.append((name, segnum, image, singles, supers))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk36-") as tmp:
        cwd = Path(tmp)
        for name, src in (("a", A_SRC), ("b", B_SRC)):
            (cwd / f"{name}.aii").write_text(src, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"{name}.aii", "-o", f"{name}.obj"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{name}.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-160:])
        for flags in (["-E"], []):
            tag = "-E" if flags else "plain"
            out = cwd / "o.load"
            if out.exists():
                out.unlink()
            r = subprocess.run([str(a.linkiigs), *flags, "--load-file", "-lseg", "A", "a.obj", "-lseg", "B", "b.obj",
                                "-o", "o.load", "-t", "TOL"], cwd=cwd, capture_output=True, text=True)
            segs = {s[0]: s for s in segments(out)} if out.exists() else {}
            sa, sb = segs.get("A"), segs.get("B")
            check(f"{tag}: links with segments A and B", sa is not None and sb is not None,
                  f"{list(segs)} {(r.stdout + r.stderr).strip()[-160:]}")
            if not (sa and sb):
                continue
            check(f"{tag}: A has no single relocation record", sa[3] == [], [hex(x) for x in sa[3]])
            check(f"{tag}: A has SUPER RELOC2 and SUPER INTERSEG1, one site each",
                  sorted(sa[4]) == [(0, 1), (2, 1)], sa[4])
            # A: LDA #own (3) / JML far (4) / own; the JML field is at 4
            field = sa[2][4:7]
            check(f"{tag}: JML field holds far's offset (2) and B's segment number ({sb[1]})",
                  field == bytes([2, 0, sb[1]]), field.hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
