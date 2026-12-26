#!/usr/bin/env python3
"""A load segment's single relocation records are in ascending site order.  Ledger LNK-34.

MPW LinkIIGS writes the relocation records that no SUPER record packs in one
ascending order of site offset, across record kinds.  Measured over Apple's
shipped files: all 60 load segments with two or more such records hold them in
merged ascending order (none is ordered only per kind).  linkiigs wrote them in
the order the references were resolved: a reference into a LATER segment
resolves after the same segment's own references, so its record came late.
Apple's SYSTEM/TOOLS/TOOL023 (Standard File, rebuilt from GSToolbox/StdFile
with --no-branch-expand) differed from the shipped file in exactly this: its
four RELOC records at $133B..$15A7 (`#^(label+$80000000)` into a later
segment) followed the cRELOC at $16F2, in 43 bytes of an otherwise identical
17012-byte file.  Only the order changes; no loaded byte does.

Checks, for `-E --load-file` and for `--load-file` alone, on
    main  PROC: LDA #^(far+$80000000) / LDA #>t1 ...   (far is a later PROC)
    second PROC: LDA #>t2 ...
  - the three records are there (RELOC at 1, cRELOC at 4 and 10);
  - they are in ascending site order.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = """\t\tMACHINE\tM65816
main\t\tPROC
\t\tLDA\t#^(far+$80000000)
\t\tLDA\t#>t1
\t\tRTL
t1\t\tDC.W\t1
\t\tENDP
second\t\tPROC
\t\tLDA\t#>t2
\t\tRTL
t2\t\tDC.W\t2
\t\tENDP
far\t\tPROC
\t\tDC.W\t3
\t\tENDP
\t\tEND
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def records(path: Path) -> list[tuple[str, int]]:
    """(kind, site offset) of every single relocation record, in file order, over all segments."""
    d, pos, out = path.read_bytes(), 0, []
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        seg = d[pos:pos + bc]
        pos += bc
        i = struct.unpack_from("<H", seg, 0x2A)[0]
        while i < len(seg) and seg[i] != 0x00:
            op = seg[i]
            if op == 0xF2:
                i += 5 + struct.unpack_from("<I", seg, i + 1)[0]
            elif op == 0xF5:
                out.append(("cRELOC", struct.unpack_from("<H", seg, i + 3)[0]))
                i += 7
            elif op == 0xF6:
                out.append(("cINTERSEG", struct.unpack_from("<H", seg, i + 3)[0]))
                i += 8
            elif op == 0xE2:
                out.append(("RELOC", struct.unpack_from("<I", seg, i + 3)[0]))
                i += 11
            elif op == 0xE3:
                out.append(("INTERSEG", struct.unpack_from("<I", seg, i + 3)[0]))
                i += 15
            elif op == 0xF7:
                i += 5 + struct.unpack_from("<I", seg, i + 1)[0]
            else:
                break
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk34-") as tmp:
        cwd = Path(tmp)
        (cwd / "p.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs), "p.aii", "-o", "p.obj"], cwd=cwd, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        for flags in (["-E", "--load-file"], ["--load-file"]):
            tag = " ".join(flags)
            out = cwd / "p.load"
            if out.exists():
                out.unlink()
            r = subprocess.run([str(a.linkiigs), *flags, "p.obj", "-o", "p.load", "-t", "TOL"],
                               cwd=cwd, capture_output=True, text=True)
            recs = records(out) if out.exists() else []
            check(f"{tag}: RELOC at 1, cRELOC at 4 and 10",
                  sorted(recs, key=lambda x: x[1]) == [("RELOC", 1), ("cRELOC", 4), ("cRELOC", 10)],
                  f"{recs} {(r.stdout + r.stderr).strip()[-160:]}")
            offs = [o for _, o in recs]
            check(f"{tag}: records in ascending site order", bool(offs) and offs == sorted(offs), offs)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
