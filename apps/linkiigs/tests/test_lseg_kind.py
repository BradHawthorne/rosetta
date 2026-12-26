#!/usr/bin/env python3
"""A load segment with no KIND of its own takes the kind of its input.  Ledger LNK-28.

MPW LinkIIGS output on the 6.0.1 disk and in the source tree:
  Applesoft.rel  `LinkIIgs Applesoft.obj`            input ROMASOFT PROC kind $4000 -> main $4000
  GENERAL, PRINTER, RAM rCDEVCode  `-lseg gen` ...   AsmIIGS PROC inputs          -> $4000
  SLOTS rCDEVCode  `-lseg Darryl:$1000`              Pascal-derived inputs        -> $0000
  network.Load     `-lseg:$1000 network`             explicit KIND                -> $1000

asmiigs writes the same $4000 for a PROC, but its object leads with an empty implicit
~MAIN (kind $0000), and linkiigs gave every load segment either the `-lseg:KIND` or 0.
A segment that places nothing (LNK-27) does not give the output its kind either.

Checks:
  - `main PROC` linked with `-lseg gen` -> kind $4000; with no -lseg -> $4000;
  - `-lseg:$1000 seg` -> $1000 (an explicit KIND wins);
  - code at file scope (a non-empty ~MAIN, kind $0000) first -> $0000;
  - (GS/OS tree present) asmiigs + linkiigs on Apple's APPLESOFT.aii -> kind $4000, as
    Apple's Applesoft.rel.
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

PROC = "\t\tMACHINE\tM65816\nmain\t\tPROC\n\t\tLDA\t#1\n\t\tRTL\n\t\tENDP\n\t\tEND\n"
FILESCOPE = "\t\tMACHINE\tM65816\n\t\tNOP\nmain\t\tPROC\n\t\tRTL\n\t\tENDP\n\t\tEND\n"


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def kinds(path: Path) -> list[tuple[str, int]]:
    d, out, pos = path.read_bytes(), [], 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        kind = struct.unpack_from("<H", d, pos + 20)[0]
        dn = struct.unpack_from("<H", d, pos + 40)[0]
        n = pos + dn + 10
        out.append((d[n + 1:n + 1 + d[n]].decode("latin-1"), kind))
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-kind-") as t:
        tmp = Path(t)

        def obj(name: str, src: str) -> Path:
            s, o = tmp / f"{name}.aii", tmp / f"{name}.obj"
            s.write_text(src, encoding="ascii", newline="\n")
            subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
            return o

        def link(o: Path, *flags: str) -> list[tuple[str, int]]:
            out = tmp / "t.Load"
            out.unlink(missing_ok=True)
            r = subprocess.run([lnk, "-x", *flags, str(o), "-o", str(out)], capture_output=True,
                               text=True, timeout=60)
            return kinds(out) if r.returncode == 0 and out.exists() else [("rc%d" % r.returncode, -1)]

        p = obj("p", PROC)
        check("fixture: ~MAIN $0000 is empty and main is $4000",
              kinds(p)[:2] == [("~MAIN", 0x0000), ("main", 0x4000)], kinds(p))
        got = link(p, "-lseg", "gen")
        check("-lseg gen takes the PROC's kind $4000", got == [("gen", 0x4000)], got)
        got = link(p)
        check("no -lseg: kind $4000", got[:1] and got[0][1] == 0x4000, got)
        got = link(p, "-lseg:$1000", "seg")
        check("-lseg:$1000 seg: the explicit KIND wins", got == [("seg", 0x1000)], got)
        f = obj("f", FILESCOPE)
        got = link(f, "-lseg", "gen")
        check("code at file scope first (non-empty ~MAIN $0000): kind $0000", got == [("gen", 0x0000)], got)

        root = corpus_location.find_corpus()
        d = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (d and (d / "Applesoft.aii").is_file() and (d / "Applesoft.rel").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            o, rel = tmp / "Applesoft.obj", tmp / "Applesoft.rel"
            subprocess.run([asm, str(d / "Applesoft.aii"), "-o", str(o)], capture_output=True,
                           text=True, timeout=120, cwd=d)
            subprocess.run([lnk, str(o), "-o", str(rel)], capture_output=True, text=True, timeout=120)
            apple = [k for n, k in kinds(d / "Applesoft.rel") if not n.startswith("~")]
            ours = [k for n, k in kinds(rel) if not n.startswith("~")] if rel.exists() else []
            check("APPLESOFT.aii linked: the code segment's kind is Apple's ($4000)",
                  apple == [0x4000] and ours == apple, f"apple {apple} ours {ours}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
