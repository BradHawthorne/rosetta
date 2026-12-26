#!/usr/bin/env python3
"""The output load segment is named by the input's LOADNAME.  Ledger LNK-30.

MPW LinkIIGS names a load segment by the LOADNAME of the object segments that go into
it.  Apple's Applesoft.obj has ROMASOFT PROC with LOADNAME `main` (AsmIIGS, no SEG),
and Applesoft.rel, linked with no -lseg, names its load segment `main`.  asmiigs now
writes that LOADNAME (ASM-103); linkiigs named the output after the first data
segment's own name (GSOS61-43), so APPLESOFT.aii linked to a segment `ROMASOFT`.

Checks (no -lseg, no --segname unless stated):
  - `alpha PROC` (LOADNAME `main`) -> load segment `main`;
  - `gamma START` (an ORCA segment, LOADNAME `gamma`) -> `gamma`;
  - an object whose LOADNAME is blank (ORCA-style) -> the segment's own name;
  - --segname and -lseg still name it;
  - (GS/OS tree present) APPLESOFT.aii -> `main`, as Apple's Applesoft.rel.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
import corpus_location  # noqa: E402

failures: list[str] = []

PROC = "\t\tMACHINE\tM65816\nalpha\t\tPROC\n\t\tLDA\t#1\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
START = "\t\tMACHINE\tM65816\ngamma\t\tSTART\n\t\tLDA\t#1\n\t\tRTL\n\t\tEND\n"


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segs(path: Path) -> list[str]:
    d, out, pos = path.read_bytes(), [], 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        n = pos + dn + 10
        out.append(d[n + 1:n + 1 + d[n]].decode("latin-1"))
        pos += bc
    return out


def blank_loadnames(src: Path, dst: Path) -> None:
    d = bytearray(src.read_bytes())
    pos = 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        d[pos + dn:pos + dn + 10] = b" " * 10
        pos += bc
    dst.write_bytes(bytes(d))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-loadname-") as t:
        tmp = Path(t)

        def obj(name: str, src: str) -> Path:
            s, o = tmp / f"{name}.aii", tmp / f"{name}.obj"
            s.write_text(src, encoding="ascii", newline="\n")
            subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
            return o

        def link(o: Path, *flags: str) -> list[str]:
            out = tmp / "t.Load"
            out.unlink(missing_ok=True)
            r = subprocess.run([lnk, "-x", "--load-file", *flags, str(o), "-o", str(out)],
                               capture_output=True, text=True, timeout=60)
            return segs(out) if r.returncode == 0 and out.exists() else ["rc%d" % r.returncode]

        p = obj("p", PROC)
        got = link(p)
        check("alpha PROC (LOADNAME main) -> load segment `main`", got == ["main"], got)
        g = obj("g", START)
        got = link(g)
        check("gamma START (LOADNAME gamma) -> `gamma`", got == ["gamma"], got)
        b = tmp / "b.obj"
        blank_loadnames(p, b)
        got = link(b)
        check("blank LOADNAME -> the segment's own name", got == ["alpha"], got)
        got = link(p, "--segname", "KEEP")
        check("--segname still wins", got == ["KEEP"], got)
        got = link(p, "-lseg", "gen")
        check("-lseg still names it", got == ["gen"], got)

        root = corpus_location.find_corpus()
        d = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (d and (d / "Applesoft.aii").is_file() and (d / "Applesoft.rel").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            o, rel = tmp / "Applesoft.obj", tmp / "Applesoft.rel"
            subprocess.run([asm, str(d / "Applesoft.aii"), "-o", str(o)], capture_output=True,
                           text=True, timeout=120, cwd=d)
            subprocess.run([lnk, str(o), "-o", str(rel)], capture_output=True, text=True, timeout=120)
            apple = [n for n in segs(d / "Applesoft.rel") if not n.startswith("~")]
            ours = [n for n in segs(rel) if not n.startswith("~")] if rel.exists() else []
            check("APPLESOFT.aii links to Apple's load segment name", apple == ["main"] and ours == apple,
                  f"apple {apple} ours {ours}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
