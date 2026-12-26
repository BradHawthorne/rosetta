#!/usr/bin/env python3
"""A load file's SUPER record is not capped at 4,096 bytes.  Ledger LNK-43.

liblink built each SUPER body in a 4,096-byte buffer, and the sites past it were written
as one cRELOC each.  Apple's shipped files hold larger SUPER bodies: Disk_4
SYSTEM/DRIVERS/ATP2.ATRAM 4,467 bytes, Disk_4 ARCHIVER 4,127; no shipped segment holds a
cRELOC (2,0) at all.  Debugger/makefile (GSOS61-84) links debug.init with 5,250 two-byte
sites: linkiigs packed 3,971 into a 4,096-byte SUPER RELOC2 and wrote 1,279 cRELOC, where
the Apple-built debug.init in the same folder has one 5,395-byte SUPER RELOC2.

Checks, for `-E --load-file` and `--load-file`, on one PROC holding 4,400 `DC.W own`
(35 pages, a SUPER body of about 4,500 bytes):
  - the segment has no single cRELOC/RELOC record;
  - it has one SUPER RELOC2 record holding all 4,400 sites, longer than 4,096 bytes;
  - each site holds own's offset (the loader adds the load address to it).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SITES = 4400
SRC = ("\t\tMACHINE\tM65816\na\t\tPROC\n"
       + "\t\tDC.W\town\n" * SITES
       + "own\t\tDC.W\t1\n\t\tENDP\n\t\tEND\n")
OWN = 2 * SITES

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def super_offsets(body: bytes) -> list[int]:
    i, page, out = 0, 0, []
    while i < len(body):
        c = body[i]
        if c & 0x80:
            page += c & 0x7F
            i += 1
            continue
        out.extend(page * 256 + b for b in body[i + 1:i + 2 + c])
        i += 2 + c
        page += 1
    return out


def segments(path: Path):
    d, pos, out = path.read_bytes(), 0, []
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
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
                supers.append((seg[i + 5], ln, super_offsets(seg[i + 6:i + 5 + ln])))
                i += 5 + ln
            else:
                break
        out.append((name, image, singles, supers))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk43-") as tmp:
        cwd = Path(tmp)
        (cwd / "a.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs.resolve()), "a.aii", "-o", "a.obj"], cwd=cwd,
                           capture_output=True, text=True, timeout=300)
        check("a.aii assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-160:])
        for flags in (["-E"], []):
            tag = "-E" if flags else "plain"
            out = cwd / "o.load"
            if out.exists():
                out.unlink()
            r = subprocess.run([str(a.linkiigs.resolve()), *flags, "--load-file", "-lseg", "A", "a.obj",
                                "-o", "o.load", "-t", "TOL"], cwd=cwd, capture_output=True, text=True,
                               timeout=300)
            segs = {s[0]: s for s in segments(out)} if out.exists() else {}
            sa = segs.get("A")
            check(f"{tag}: links with segment A", sa is not None,
                  f"{list(segs)} {(r.stdout + r.stderr).strip()[-160:]}")
            if not sa:
                continue
            _, image, singles, supers = sa
            check(f"{tag}: no single relocation record", singles == [], f"{len(singles)} records")
            reloc2 = [s for s in supers if s[0] == 0]
            check(f"{tag}: one SUPER RELOC2 holding all {SITES} sites",
                  len(reloc2) == 1 and reloc2[0][2] == list(range(0, OWN, 2)),
                  [(t, ln, len(o)) for t, ln, o in supers])
            check(f"{tag}: the SUPER RELOC2 body is longer than 4,096 bytes",
                  bool(reloc2) and reloc2[0][1] > 4096, [ln for _, ln, _ in reloc2])
            bad = [o for o in range(0, OWN, 2) if image[o:o + 2] != struct.pack("<H", OWN)]
            check(f"{tag}: every site holds own's offset (${OWN:04X})", not bad,
                  f"{len(bad)} differ, first at {bad[0]:#x}" if bad else "")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
