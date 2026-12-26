#!/usr/bin/env python3
"""OMF version 1 objects are read, not refused.  Ledger L65-19.

APW 1.0 writes OMF version 1 (ORCA/M 2.0 manual, Appendix B p. 487: version 1
is the format "used by ... early versions of ORCA/M and the Apple
Programmer's Workshop on the Apple IIGS"; the same page says the ORCA linker
and utilities accept versions 1, 2 and 2.1).  Every reader here assumed
version 2, so linkiigs refused APW's own objects:

    truncated or corrupt OMF: segment at offset 0 declares BYTECNT 1

The three differences, each read off APW's BUSY.ROOT and cited:

    +$00  BLOCKCOUNT -- 512-byte blocks; segments end in zero fill (p. 489)
    +$0C  TYPE, one byte: type in bits 0-4, attributes in 5/6/7 (p. 489);
          version 2 puts the attributes in KIND bits 13/14/15 (p. 490)
    GLOBAL/LOCAL/GEQU/EQU length attribute: one byte, not two (p. 494)

The proof is a twin: the same program written once as version 1 and once as
version 2 must link to the same bytes, and the code bytes are checked
outright.

What follows END up to the block boundary is not part of the segment.  APW 1.0
does not clear its output buffer: all 13 segments of Apple's BusyBox objects
(European disk 0788) carry stale bytes there, fragments of earlier records and
segment headers.  So stale fill must link exactly like zero fill.  Damage stays
loud: a v1 record stream with no END inside its blocks, a BLOCKCOUNT past the
end of the file, and a v1 LABLEN this reader does not support are refused with
a message.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def pstr(s: bytes) -> bytes:
    return bytes([len(s)]) + s


def segment(name: bytes, type_v1: int, length: int, body: bytes, version: int,
            lablen: int = 0, fill: int = 0) -> bytes:
    """One object segment.  DISPNAME is 44 in both versions (p. 488)."""
    names = b" " * 10 + pstr(name)
    dispname = 44
    dispdata = dispname + len(names)
    h = bytearray(44)
    struct.pack_into("<I", h, 8, length)                 # LENGTH
    h[13], h[14], h[15] = lablen, 4, version             # LABLEN NUMLEN VERSION
    struct.pack_into("<I", h, 16, 0x10000)               # BANKSIZE
    struct.pack_into("<H", h, 40, dispname)
    struct.pack_into("<H", h, 42, dispdata)
    if version == 1:
        h[12] = type_v1                                  # TYPE (1 byte)
        raw = bytes(h) + names + body
        blocks = (len(raw) + 511) // 512
        struct.pack_into("<I", h, 0, blocks)             # BLOCKCOUNT
        raw = bytes(h) + names + body
        pad = bytearray(blocks * 512 - len(raw))
        if fill:
            # Stale buffer bytes, shaped like APW's: a header fragment and name.
            stale = b"\x2c\x00\x42\x00" + b" " * 10 + pstr(b"doAboutItem") + b"\xE6\xF4\x55"
            for k in range(len(pad)):
                pad[k] = stale[k % len(stale)]
        return raw + bytes(pad)
    kind = (type_v1 & 0x1F) | ((type_v1 & 0xE0) << 8)
    struct.pack_into("<H", h, 20, kind)                  # KIND (2 bytes)
    struct.pack_into("<I", h, 0, dispdata + len(body))   # BYTECNT
    return bytes(h) + names + body


def lenattr(n: int, version: int) -> bytes:
    return bytes([n]) if version == 1 else struct.pack("<H", n)


def main_body(version: int) -> bytes:
    # LDA datum ; RTS ; DC I2'konst'
    return (b"\x01\xAD"
            + b"\xEB\x02" + b"\x83" + pstr(b"datum") + b"\x00"
            + b"\x01\x60"
            + b"\xEB\x02" + b"\x83" + pstr(b"konst") + b"\x00"
            + b"\x00")


def data_body(version: int) -> bytes:
    # 2 bytes, GLOBAL datum (len 2, 'N', public), 2 bytes, GEQU konst = $5678 (type G)
    return (b"\x02\x11\x22"
            + b"\xE6" + pstr(b"datum") + lenattr(2, version) + b"N\x00"
            + b"\x02\x34\x12"
            + b"\xE7" + pstr(b"konst") + lenattr(0, version) + b"G\x00"   # p. 345: G = EQU/GEQU
            + b"\x81" + struct.pack("<I", 0x5678) + b"\x00"
            + b"\x00")


def objects(version: int, **kw) -> tuple[bytes, bytes]:
    a = segment(b"main", 0x00, 6, main_body(version), version)
    b = segment(b"dseg", 0x01, 4, data_body(version), version, **kw)
    return a, b


def run(cmd, cwd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120,
                          errors="replace", cwd=cwd)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--linkiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        def write(name: str, data: bytes) -> str:
            p = os.path.join(td, name)
            with open(p, "wb") as fh:
                fh.write(data)
            return p

        images = {}
        for v in (1, 2):
            a, b = objects(v)
            if v == 1:
                check("fixture: v1 segments are whole 512-byte blocks",
                      len(a) == 512 and len(b) == 512, f"{len(a)}, {len(b)}")
            pa, pb = write(f"a{v}.obj", a), write(f"b{v}.obj", b)
            out = os.path.join(td, f"prog{v}")
            r = run([args.linkiigs, pa, pb, "-o", out], td)
            check(f"v{v} objects link", r.returncode == 0,
                  (r.stdout + r.stderr).strip()[-200:])
            if r.returncode == 0:
                with open(out, "rb") as fh:
                    images[v] = fh.read()

        if 1 in images and 2 in images:
            check("v1 and v2 twins link to identical bytes",
                  images[1] == images[2],
                  f"{len(images[1])} vs {len(images[2])} bytes")
            # main at 0, dseg follows: datum = 6 + 2 = 8, konst = $5678
            check("code bytes: LDA datum / RTS / DC I2'konst' / dseg = AD 08 00 60 78 56 11 22",
                  bytes.fromhex("AD08006078561122") in images[1],
                  images[1].hex()[:160])

        a1, b1 = objects(1)
        pb1 = write("b1d.obj", b1)
        d = run([args.dumpiigs, pb1], td)
        txt = d.stdout
        check("dumpiigs walks the v1 object", d.returncode == 0 and "<trunc>" not in txt,
              (d.stderr or "").strip()[-160:])
        check("dumpiigs: header reported as v1, one block, KIND $0001",
              "omf=v1 blocks=1 kind=$0001" in txt, txt.splitlines()[1:2])
        check("dumpiigs: GLOBAL datum read with the one-byte length attribute",
              "sym=datum type=$4E priv=0" in txt,
              [l.strip() for l in txt.splitlines() if "sym=" in l])
        check("dumpiigs: GEQU konst read with the one-byte length attribute",
              any("sym=konst" in l and "TYPE=$47" in l.upper() and "5678" in l.upper() for l in txt.splitlines()),
              [l.strip() for l in txt.splitlines() if "konst" in l])
        j = run([args.dumpiigs, "--json", pb1], td)
        check("dumpiigs --json: not aborted", '"aborted":false' in j.stdout,
              j.stdout[-120:])

        # Stale fill after END is ignored, as APW's own objects require.
        a1, stale = objects(1, fill=1)
        pa, pst = write("a1s.obj", a1), write("bstale.obj", stale)
        outs = os.path.join(td, "stale")
        r = run([args.linkiigs, pa, pst, "-o", outs], td)
        same = False
        if r.returncode == 0 and 1 in images:
            with open(outs, "rb") as fh:
                same = fh.read() == images[1]
        check("stale (non-zero) fill after END links exactly like zero fill",
              r.returncode == 0 and same,
              f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-160:]}")
        d = run([args.dumpiigs, pst], td)
        check("dumpiigs stops at END and does not walk stale fill",
              d.returncode == 0 and "sym=doAboutItem" not in d.stdout
              and "<trunc>" not in d.stdout, (d.stderr or "").strip()[-160:])

        # Damage stays loud.
        a1, b1 = objects(1)
        dispdata = struct.unpack_from("<H", b1, 42)[0]
        end_at = dispdata + len(data_body(1)) - 1
        assert b1[end_at] == 0
        rest = 512 - end_at
        filler = (b"\x02\xAA\xAA" if rest % 2 else b"") + b"\x01\xAA" * (rest // 2 - (1 if rest % 2 else 0))
        noend = b1[:end_at] + filler
        assert len(noend) == 512, len(noend)
        pa, pne = write("a1n.obj", a1), write("bnoend.obj", noend)
        r = run([args.linkiigs, pa, pne, "-o", os.path.join(td, "x1")], td)
        check("a v1 stream with no END inside its blocks is refused",
              r.returncode != 0 and "no END" in (r.stdout + r.stderr),
              f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-160:]}")
        two = bytearray(b1)
        struct.pack_into("<I", two, 0, 2)          # BLOCKCOUNT 2, file has 1
        pa, ptwo = write("a1t.obj", a1), write("btwo.obj", bytes(two))
        r = run([args.linkiigs, pa, ptwo, "-o", os.path.join(td, "x3")], td)
        check("a BLOCKCOUNT past the end of the file is refused",
              r.returncode != 0 and "truncated" in (r.stdout + r.stderr),
              f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-160:]}")
        a1, lab = objects(1, lablen=10)
        pa, plab = write("a1y.obj", a1), write("blab.obj", lab)
        r = run([args.linkiigs, pa, plab, "-o", os.path.join(td, "x2")], td)
        check("v1 LABLEN 10 is refused, not guessed",
              r.returncode != 0 and "LABLEN" in (r.stdout + r.stderr),
              f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-160:]}")

    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS: OMF v1 objects read and link byte-identically to their v2 twins")
    return 0


if __name__ == "__main__":
    sys.exit(main())