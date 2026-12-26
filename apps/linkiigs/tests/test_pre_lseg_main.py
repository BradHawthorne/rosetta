#!/usr/bin/env python3
"""Objects named before the first -lseg form a load segment `main`.  Ledger LNK-37.

GSToolbox/ControlMgr/makefile links

    Linkiigs ControlMgr.asm.obj ... DummyDrag.asm.obj -lseg StatText stattextproc.asm.obj
             -lseg:dynamic Pics picproc.asm.obj -o Tool016

and Apple's SYSTEM/TOOLS/TOOL016 has the segments ~ExpressLoad, main (12489
bytes, kind $0000), StatText, ~JumpTable, Pics: the objects before the first
-lseg are their own static segment, named `main`.  linkiigs put them into the
first -lseg's segment, so StatText held everything (13667 bytes) and there was
no `main`.

Checks (A.omf, then `-lseg Second` B.omf):
  - the load segments are main then Second (kinds come from the inputs, LNK-28);
  - main holds A's code and Second holds B's;
  - with `-lseg First` ahead of A there is no `main` segment;
  - with no -lseg at all there is still one segment.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

A = "\t\tMACHINE\tM65816\nRoutA\t\tPROC\n\t\tLDA\t#$1111\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
B = "\t\tMACHINE\tM65816\nRoutB\t\tPROC\n\t\tLDA\t#$2222\n\t\tRTL\n\t\tENDP\n\t\tEND\n"

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segs(path: Path):
    """[(name, kind, body bytes)] of a load file."""
    d, pos, out = path.read_bytes(), 0, []
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        name = d[pos + dn + 11:pos + dn + 11 + d[pos + dn + 10]].decode("latin-1")
        out.append((name, struct.unpack_from("<H", d, pos + 0x14)[0], d[pos:pos + bc]))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk37-") as tmp:
        cwd = Path(tmp)
        for n, src in (("a", A), ("b", B)):
            (cwd / f"{n}.s").write_text(src, encoding="ascii", newline="\n")
            subprocess.run([str(a.asmiigs.resolve()), f"{n}.s", "-o", f"{n}.omf"], cwd=cwd,
                           capture_output=True)

        def link(*argv):
            out = cwd / "out.s16"
            out.unlink(missing_ok=True)
            r = subprocess.run([str(a.linkiigs.resolve()), "--load-file", *argv, "-o", "out.s16"],
                               cwd=cwd, capture_output=True, text=True, timeout=120)
            return (segs(out) if out.exists() else []), (r.stdout + r.stderr).strip()[-160:]

        s, err = link("a.omf", "-lseg", "Second", "b.omf")
        names = [n for n, _, _ in s]
        check("objects before the first -lseg: segments main, Second",
              names == ["main", "Second"], f"{names} {err}")
        body = {n: b for n, _, b in s}
        check("  ...main holds A's code, Second holds B's",
              b"\xa9\x11\x11" in body.get("main", b"") and b"\xa9\x22\x22" in body.get("Second", b"")
              and b"\xa9\x22\x22" not in body.get("main", b""))
        s, err = link("-lseg", "First", "a.omf", "-lseg", "Second", "b.omf")
        check("-lseg ahead of every object: no main segment",
              [n for n, _, _ in s] == ["First", "Second"], f"{[n for n, _, _ in s]} {err}")
        s, err = link("a.omf", "b.omf")
        check("no -lseg at all: one segment", len(s) == 1, f"{[n for n, _, _ in s]} {err}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
