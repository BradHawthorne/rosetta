#!/usr/bin/env python3
"""`-org ADDR` on a link whose segment already says `ORG ADDR` is not padded from 0.  Ledger LNK-54.

GS.OS/MakeFiles/make.p8 links each P8 driver with the address its source already gives:
`TCLOCK_P1 PROC ORG $D742` / `linkiigs tclock.n.obj -org $d742`, `sel.n` and `sel.alt.n`
at $1000, `xrwtot.n` at $D000.  Linked without `-org`, linkiigs writes such a segment as a
fixed image (LNK-24): header ORG $D742, the 125 code bytes, no padding.  With `-org` that
rule was skipped and the image was padded up from 0: tclock.out held $D742 zero bytes
ahead of the code, MakeBinIIGS kept them, and the OverlayIIGS steps that assemble P8 grew
ProdosBIN to 68,074 bytes against Apple's 17,128.

Checks (one PROC at ORG $D742 that loads its own address):
  * `-org $D742` writes the same load segment as no `-org`: the code only, 7 bytes;
  * the operand is the absolute address, $D742;
  * with `-org $D742` the header ORG is $D742;
  * `-org $D000` (not the source's ORG) still pads up from $D000: 0x742 + 7 bytes, so
    a different address keeps its old meaning.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("        MACHINE M65816\n"
       "P       PROC    ORG $D742\n"
       "        LONGA   ON\n"
       "        lda     #P\n"
       "        lda     P\n"
       "        rts\n"
       "        ENDP\n"
       "        END\n")
CODE = bytes.fromhex("a942d7ad42d760")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(data: bytes):
    """(org, body) of each OMF v2 segment; body = bytes from DISPDATA to the end."""
    out, pos = [], 0
    while pos + 0x2C <= len(data):
        bytecnt = struct.unpack_from("<I", data, pos)[0]
        if bytecnt == 0:
            break
        org = struct.unpack_from("<I", data, pos + 0x18)[0]
        disp = struct.unpack_from("<H", data, pos + 0x2A)[0]
        out.append((org, data[pos + disp:pos + bytecnt]))
        pos += bytecnt
    return out


def lconst(body: bytes) -> bytes:
    """The first LCONST ($F2) record's data."""
    if body[:1] == b"\xf2":
        n = struct.unpack_from("<I", body, 1)[0]
        return body[5:5 + n]
    return b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="lnk-org54-") as t:
        tmp = Path(t)
        (tmp / "d.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, "d.aii", "-o", "d.obj"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr)[-200:])

        def link(name: str, *opts: str):
            r = subprocess.run([lnk, "d.obj", *opts, "-x", "-o", name], cwd=tmp,
                               capture_output=True, text=True)
            check(f"links {' '.join(opts) or '(no -org)'}", r.returncode == 0,
                  (r.stdout + r.stderr)[-200:])
            p = tmp / name
            return segments(p.read_bytes()) if p.is_file() else []

        plain = link("plain.out")
        same = link("same.out", "-org", "$D742")
        other = link("other.out", "-org", "$D000")
        pc = lconst(plain[0][1]) if plain else b""
        sc = lconst(same[0][1]) if same else b""
        oc = lconst(other[0][1]) if other else b""
        check("no -org: the code only", pc == CODE, pc[:16].hex())
        check("-org $D742: the code only, as without -org", sc == CODE, f"{len(sc)} bytes")
        check("-org $D742: header ORG $D742", bool(same) and same[0][0] == 0xD742,
              f"${same[0][0]:X}" if same else "no segment")
        check("-org $D000: still padded up from $D000", len(oc) == 0x742 + len(CODE)
              and oc[0x742:] [:1] == CODE[:1], f"{len(oc)} bytes")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
