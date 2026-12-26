#!/usr/bin/env python3
"""--omf1 writes the load file as APW 1.0's linker does.  Ledger LNK-70.

APW's own output (Apple's aii.busybox, European disk 0788, and 18 more
APW-linked load files) is OMF version 1: LABLEN 10, NUMLEN 4, RESSPC 0,
header bytes $14-$21 zero, DISPNAME 44, DISPDATA 64, LOADNAME ten spaces,
SEGNAME ten space-padded bytes (blank when the objects' LOADNAME is blank),
the data (LCONST, DS) then every relocation record in ascending offset
order -- cRELOC and cINTERSEG -- then END and zero fill to whole 512-byte
blocks.  A relocated field holds the record's value shifted: BusyBox's
bank-byte sites hold 0 (MPW LinkIIGS stores the unshifted value, LNK-29).

Fixture: main = LDA datum ; PEA ^datum ; JSL datum ; dat = 11 22 [datum] 33 44,
RESSPC 4.  Linked as one load segment, datum is $0C:

  header  v1, BLOCKCOUNT 1, LENGTH 18, TYPE 0, SEGNAME ten spaces
  body    LCONST 14: AD 0C 00 F4 00 00 22 0C 00 00 11 22 33 44
          DS 4
          cRELOC 2,0,$0001,$000C  cRELOC 2,-16,$0004,$000C  cRELOC 3,0,$0007,$000C
          END, zero fill to 512

Linked as two load segments (-lseg one main, -lseg two dat) the references
are cINTERSEG to segment 2 offset 2.  KIND attributes version 1 cannot
state, a name over ten characters, and --omf1 with -E are refused; -apw is
unchanged (version 2).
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


def segment(name: bytes, length: int, body: bytes, resspc: int = 0) -> bytes:
    names = b" " * 10 + pstr(name)
    h = bytearray(44)
    struct.pack_into("<I", h, 0, 44 + len(names) + len(body))
    struct.pack_into("<I", h, 4, resspc)
    struct.pack_into("<I", h, 8, length)
    h[13], h[14], h[15] = 0, 4, 2
    struct.pack_into("<I", h, 16, 0x10000)
    struct.pack_into("<H", h, 34, 1)
    struct.pack_into("<HH", h, 40, 44, 44 + len(names))
    return bytes(h) + names + body


def ref(n: int, shift: int = 0) -> bytes:
    e = b"\x83" + pstr(b"datum")
    if shift:
        e += b"\x81" + struct.pack("<i", shift) + b"\x07"
    return b"\xEB" + bytes([n]) + e + b"\x00"


MAIN = segment(b"main", 10, b"\x01\xAD" + ref(2) + b"\x01\xF4" + ref(2, -16)
               + b"\x01\x22" + ref(3) + b"\x00")
DAT = segment(b"dat", 8, b"\x02\x11\x22" + b"\xE6" + pstr(b"datum") + b"\x02\x00N\x00"
              + b"\x02\x33\x44\x00", resspc=4)


def walk(img: bytes):
    """[(header bytes, [records...], end offset)] for an OMF v1 file."""
    segs, off = [], 0
    while off + 64 <= len(img):
        blocks = struct.unpack_from("<I", img, off)[0]
        if blocks == 0:
            break
        p, recs = off + 64, []
        while True:
            op = img[p]
            if op == 0:
                recs.append(("END",)); p += 1; break
            if op == 0xF2:
                n = struct.unpack_from("<I", img, p + 1)[0]
                recs.append(("LCONST", img[p + 5:p + 5 + n].hex())); p += 5 + n
            elif op == 0xF1:
                recs.append(("DS", struct.unpack_from("<I", img, p + 1)[0])); p += 5
            elif op == 0xF5:
                recs.append(("cRELOC",) + struct.unpack_from("<BbHH", img, p + 1)); p += 7
            elif op == 0xF6:
                recs.append(("cINTERSEG",) + struct.unpack_from("<BbHBH", img, p + 1)); p += 8
            else:
                recs.append((f"?{op:02X}",)); break
        segs.append((img[off:off + 64], recs, img[p:off + blocks * 512]))
        off += blocks * 512
    return segs, off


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

        a, b = write("main.obj", MAIN), write("dat.obj", DAT)

        out = os.path.join(td, "one")
        r = run([args.linkiigs, "--omf1", a, b, "-o", out], td)
        check("--omf1 links", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        if r.returncode == 0:
            img = open(out, "rb").read()
            segs, end = walk(img)
            check("whole 512-byte blocks, one segment", len(img) == 512 and len(segs) == 1
                  and end == len(img), f"{len(img)} bytes, {len(segs)} segment(s)")
            if segs:
                h, recs, fill = segs[0]
                want = bytearray(64)
                struct.pack_into("<III", want, 0, 1, 0, 18)
                want[12:16] = bytes([0x00, 10, 4, 1])
                struct.pack_into("<I", want, 16, 0x10000)
                struct.pack_into("<H", want, 34, 1)
                struct.pack_into("<HH", want, 40, 44, 64)
                want[44:64] = b" " * 20
                check("header: v1 LABLEN 10, LENGTH 18, RESSPC 0, blank LOADNAME and SEGNAME",
                      h == bytes(want), f"\n      got  {h.hex()}\n      want {bytes(want).hex()}")
                check("records: LCONST, DS 4, three cRELOC by offset, END",
                      recs == [("LCONST", "ad0c00f4000022 0c000011223344".replace(" ", "")),
                               ("DS", 4),
                               ("cRELOC", 2, 0, 1, 0x0C), ("cRELOC", 2, -16, 4, 0x0C),
                               ("cRELOC", 3, 0, 7, 0x0C), ("END",)], repr(recs))
                check("zero fill after END", fill == bytes(len(fill)))
            d = run([args.dumpiigs, out], td)
            check("dumpiigs reads the --omf1 file back", d.returncode == 0
                  and "aborted=false" in d.stdout and "lablen=10" in d.stdout,
                  (d.stdout + d.stderr).strip()[-200:])

        out2 = os.path.join(td, "two")
        r = run([args.linkiigs, "--omf1", "-lseg", "one", a, "-lseg", "two", b, "-o", out2], td)
        check("--omf1 with two load segments links", r.returncode == 0,
              (r.stdout + r.stderr).strip()[-200:])
        if r.returncode == 0:
            segs, _ = walk(open(out2, "rb").read())
            names = [s[0][54:64] for s in segs]
            check("SEGNAMEs `one` and `two`, space-padded",
                  names == [b"one       ", b"two       "], repr(names))
            if len(segs) == 2:
                check("segment 1: LCONST, then three cINTERSEG to segment 2 offset 2",
                      segs[0][1] == [("LCONST", "ad0200f4000022020000"),
                                     ("cINTERSEG", 2, 0, 1, 2, 2), ("cINTERSEG", 2, -16, 4, 2, 2),
                                     ("cINTERSEG", 3, 0, 7, 2, 2), ("END",)], repr(segs[0][1]))
                check("segment 2: LCONST 11 22 33 44, DS 4, LENGTH 8",
                      segs[1][1] == [("LCONST", "11223344"), ("DS", 4), ("END",)]
                      and struct.unpack_from("<I", segs[1][0], 8)[0] == 8, repr(segs[1][1]))

        for tag, cmd, needle in (
                ("KIND $1000 (no-special-memory)", ["-lseg:$1000", "one", a, b], "cannot"),
                ("a SEGNAME longer than 10", ["-lseg", "elevenchars", a, b], "LABLEN 10"),
                ("--omf1 with -E", ["-E", a, b], "ExpressLoad")):
            r = run([args.linkiigs, "--omf1", *cmd, "-o", os.path.join(td, "bad")], td)
            m = r.stdout + r.stderr
            check(f"refused: {tag}", r.returncode != 0 and needle in m
                  and not os.path.exists(os.path.join(td, "bad")), f"rc={r.returncode} {m.strip()[-200:]}")

        out3 = os.path.join(td, "apw")
        r = run([args.linkiigs, "-apw", a, b, "-o", out3], td)
        check("-apw is unchanged: OMF version 2", r.returncode == 0
              and open(out3, "rb").read()[15] == 2, (r.stdout + r.stderr).strip()[-200:])

    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS: --omf1 writes APW 1.0's load-file form")
    return 0


if __name__ == "__main__":
    sys.exit(main())