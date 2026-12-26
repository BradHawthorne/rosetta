#!/usr/bin/env python3
"""A segment that places no bytes does not decide where a fixed image starts.
Ledger LNK-27.

LNK-24: when every input segment carries its own ORG, the linked output is a
fixed-address image whose header ORG is the lowest input ORG, with no pad
below it.  asmiigs writes an implicit ~MAIN segment ahead of the first PROC;
when only equates or RECORD templates precede the PROC it is empty (length 0,
ORG 0).  That one empty segment made the rule fail: Apple's APPLESOFT.aii,
assembled by asmiigs and linked, became one $F800-byte segment at ORG 0,
zero-padded up to $D000, and MakeBinIIGS wrote 63488 bytes instead of 10240.
A 0-length segment has no bytes to place, so it takes no part in the decision.

Checks:
  - equates, then `p PROC ORG $1000`: the link is one segment at ORG $1000 of
    length 4, `LDA p` reads $1000;
  - a non-empty ORG-0 segment still makes the output relocatable (ORG 0);
  - (GS/OS tree present) asmiigs on Apple's APPLESOFT.aii, then linkiigs: one
    $2800-byte segment at $D000; MakeBinIIGS writes 10240 bytes.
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


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(d: bytes) -> list[tuple[str, int, int]]:
    """(name, length, org) of each OMF v2 segment."""
    out, pos = [], 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        length = struct.unpack_from("<I", d, pos + 8)[0]
        org = struct.unpack_from("<I", d, pos + 24)[0]
        dn = struct.unpack_from("<H", d, pos + 40)[0]
        n = pos + dn + 10
        out.append((d[n + 1:n + 1 + d[n]].decode("latin-1"), length, org))
        pos += bc
    return out


EQU_THEN_ORG = """\t\tMACHINE\tM65816
K1\t\tEQU\t$12
p\t\tPROC\tORG $1000
\t\tLDA\tp
\t\tRTS
\t\tENDP
\t\tEND
"""

CODE_THEN_ORG = """\t\tMACHINE\tM65816
\t\tNOP
p\t\tPROC\tORG $1000
\t\tRTS
\t\tENDP
\t\tEND
"""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--makebiniigs", required=True, help="scripts/makebiniigs.py")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk-empty-") as t:
        tmp = Path(t)

        def build(name: str, src: str):
            s = tmp / f"{name}.aii"
            s.write_text(src, encoding="ascii", newline="\n")
            o, l = tmp / f"{name}.obj", tmp / f"{name}.rel"
            r1 = subprocess.run([a.asmiigs, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
            r2 = subprocess.run([a.linkiigs, str(o), "-o", str(l)], capture_output=True, text=True, timeout=60)
            obj = segments(o.read_bytes()) if o.exists() else []
            rel = segments(l.read_bytes()) if l.exists() else []
            return r1.returncode, r2.returncode, obj, rel, l, (r1.stderr + r2.stderr).strip()[-160:]

        rc1, rc2, obj, rel, relp, err = build("eq", EQU_THEN_ORG)
        check("fixture: the object leads with an empty ~MAIN", obj[:1] == [("~MAIN", 0, 0)], obj)
        check("equates then PROC ORG $1000: one segment at $1000, length 4",
              rc1 == 0 and rc2 == 0 and [(x[1], x[2]) for x in rel] == [(4, 0x1000)], f"{rel} {err}")
        binf = tmp / "eq.bin"
        subprocess.run([sys.executable, "-E", "-s", a.makebiniigs, str(relp), "-o", str(binf)],
                       capture_output=True, text=True, timeout=60)
        b = binf.read_bytes() if binf.exists() else b""
        check("LDA p reads $1000", b[:3] == b"\xad\x00\x10", b[:4].hex())

        rc1, rc2, obj, rel, relp, err = build("code", CODE_THEN_ORG)
        check("a non-empty ORG-0 segment keeps the output relocatable (ORG 0)",
              rc1 == 0 and rc2 == 0 and len(rel) == 1 and rel[0][2] == 0, f"{rel} {err}")

        print("\nApple's APPLESOFT.aii through asmiigs and linkiigs")
        root = corpus_location.find_corpus()
        d = Path(root) / "GSFirmware" / "Applesoft" if root else None
        if not (d and (d / "Applesoft.aii").is_file() and (d / "Applesoft").is_file()):
            print("  SKIP  GS/OS tree not present")
        else:
            obj, rel, binf = tmp / "Applesoft.obj", tmp / "Applesoft.rel", tmp / "Applesoft"
            subprocess.run([a.asmiigs, str(d / "Applesoft.aii"), "-o", str(obj)],
                           capture_output=True, text=True, timeout=120, cwd=d)
            r2 = subprocess.run([a.linkiigs, str(obj), "-o", str(rel)], capture_output=True, text=True,
                                timeout=120)
            rs = segments(rel.read_bytes()) if rel.exists() else []
            check("Applesoft.rel is one $2800-byte segment at $D000 (no pad from 0)",
                  r2.returncode == 0 and [(x[1], x[2]) for x in rs] == [(0x2800, 0xD000)], rs)
            r3 = subprocess.run([sys.executable, "-E", "-s", a.makebiniigs, str(rel), "-o", str(binf)],
                                capture_output=True, text=True, timeout=120)
            ours = binf.read_bytes() if binf.exists() else b""
            check("MakeBinIIGS writes 10240 bytes, the size of Apple's Applesoft",
                  r3.returncode == 0 and len(ours) == 10240, f"ours {len(ours)} bytes {r3.stderr[-120:]}")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
