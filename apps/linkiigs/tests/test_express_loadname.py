#!/usr/bin/env python3
"""An ExpressLoad file's LOADNAME fields are zero, as MPW LinkIIGS writes them.  Ledger LNK-31.

Apple's GSFirmware/Applesoft/Applesoft.rel (`LinkIIgs Applesoft.obj`: ExpressLoad, as
LinkIIGS links without -x) and A.U.G/Installer/Objects/Installer.Load hold 10 zero
bytes in every segment's LOADNAME, ~ExpressLoad included.  LNK-29 made the plain
load-file writer do so; the ExpressLoad writer still wrote 10 spaces, and with LNK-29
and LNK-30 those 20 bytes were all that kept APPLESOFT.aii from linking
byte-identical to Applesoft.rel.

Checks:
  - `-E` on a PROC: every segment's LOADNAME is zero;
  - (GS/OS tree present) APPLESOFT.aii, assembled and linked `-E --load-file`, is
    byte-identical to Apple's Applesoft.rel.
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


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def loadnames(path: Path) -> list[bytes]:
    d, out, pos = path.read_bytes(), [], 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        out.append(d[pos + dn:pos + dn + 10])
        pos += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-elname-") as t:
        tmp = Path(t)
        s, o, out = tmp / "p.aii", tmp / "p.obj", tmp / "p.Load"
        s.write_text(PROC, encoding="ascii", newline="\n")
        subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
        r = subprocess.run([lnk, "-E", "--load-file", str(o), "-o", str(out)],
                           capture_output=True, text=True, timeout=60)
        names = loadnames(out) if r.returncode == 0 and out.exists() else []
        check("-E: two segments (~ExpressLoad and the code)", len(names) == 2, names)
        check("-E: every LOADNAME is zero", bool(names) and all(n == bytes(10) for n in names), names)

        root = corpus_location.find_corpus()
        d = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (d and (d / "Applesoft.aii").is_file() and (d / "Applesoft.rel").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            ao, rel = tmp / "Applesoft.obj", tmp / "Applesoft.rel"
            subprocess.run([asm, str(d / "Applesoft.aii"), "-o", str(ao)], capture_output=True,
                           text=True, timeout=120, cwd=d)
            subprocess.run([lnk, "-E", "--load-file", str(ao), "-o", str(rel)], capture_output=True,
                           text=True, timeout=120)
            apple = (d / "Applesoft.rel").read_bytes()
            ours = rel.read_bytes() if rel.exists() else b""
            diff = sum(1 for x, y in zip(apple, ours) if x != y) + abs(len(apple) - len(ours))
            check("APPLESOFT.aii links byte-identical to Apple's Applesoft.rel", ours == apple,
                  f"{len(ours)} vs {len(apple)} bytes, {diff} differ")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
