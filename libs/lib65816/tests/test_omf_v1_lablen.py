#!/usr/bin/env python3
"""OMF version 1 with fixed-length labels (LABLEN 10) is read.  Ledger L65-20.

ORCA/M 2.0 Appendix B (p. 490): LABLEN "can range from zero to ten.  A
label length of zero indicates that labels are variable length ... Fixed
length labels are padded on the right with spaces."  APW 1.0's load files
use LABLEN 10: Apple's BusyBox (European disk 0788) and the APDA sampler
programs carry a 10-byte SEGNAME with no length byte (DISPDATA = DISPNAME +
10 + 10), often all spaces.  L65-19 refused LABLEN != 0 outright.

Those files name no label in any record (LCONST, DS, cRELOC, cINTERSEG,
END), and every record reader here takes a length-prefixed label, so a
record that names a fixed-length label is still refused (tool_gap) rather
than misread.

Checks:
  * a v1 LABLEN 10 object (no labels in its records) links to the same bytes
    as its LABLEN 0 twin: AD 04 00 60 00 00 EA EA;
  * dumpiigs reads a load-file-shaped v1 LABLEN 10 file: a blank SEGNAME and
    `~globals`, LCONST/DS/cRELOC/END, stale bytes after END not walked;
  * GLOBAL, or an EXPR naming a label, in a LABLEN 10 segment is refused
    (tool_gap); a DISPDATA that is not DISPNAME + 10 + LABLEN is refused;
    LABLEN 11 is refused (outside the format).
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


STALE = b"\x2c\x00\x40\x00" + b" " * 10 + b"doAboutItem" + b"\xE6\xF4\x55"


def seg_v1(name: bytes, type_v1: int, length: int, body: bytes, lablen: int) -> bytes:
    if lablen:
        names = b" " * 10 + name.ljust(lablen, b" ")
    else:
        names = b" " * 10 + pstr(name)
    h = bytearray(44)
    struct.pack_into("<I", h, 8, length)
    h[12], h[13], h[14], h[15] = type_v1, lablen, 4, 1
    struct.pack_into("<I", h, 16, 0x10000)
    struct.pack_into("<H", h, 34, 1)
    struct.pack_into("<HH", h, 40, 44, 44 + len(names))
    raw = bytes(h) + names + body
    blocks = (len(raw) + 511) // 512
    struct.pack_into("<I", h, 0, blocks)
    raw = bytes(h) + names + body
    pad = bytes(STALE[k % len(STALE)] for k in range(blocks * 512 - len(raw)))
    return raw + pad


# LDA main+4 (SegDisp, no label) ; RTS ; DS 2
MAIN = (b"\x01\xAD" + b"\xEB\x02\x87" + struct.pack("<I", 4) + b"\x00"
        + b"\x01\x60" + b"\xF1" + struct.pack("<I", 2) + b"\x00")
DATA = b"\x02\xEA\xEA\x00"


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

        img = {}
        for lab in (10, 0):
            obj = seg_v1(b"main", 0x00, 6, MAIN, lab) + seg_v1(b"data", 0x01, 2, DATA, lab)
            if lab:
                check("fixture: LABLEN 10 SEGNAME is 10 bytes, DISPDATA 64",
                      struct.unpack_from("<H", obj, 42)[0] == 64 and obj[54:64] == b"main      ")
            p = write(f"o{lab}.obj", obj)
            out = os.path.join(td, f"p{lab}")
            r = run([args.linkiigs, p, "-o", out], td)
            check(f"v1 LABLEN {lab} object links", r.returncode == 0,
                  (r.stdout + r.stderr).strip()[-200:])
            if r.returncode == 0:
                img[lab] = open(out, "rb").read()
        if 10 in img and 0 in img:
            check("LABLEN 10 and LABLEN 0 twins link to identical bytes", img[10] == img[0],
                  f"{len(img[10])} vs {len(img[0])}")
            check("code bytes AD 04 00 60 00 00 EA EA",
                  bytes.fromhex("AD0400600000EAEA") in img[10], img[10].hex()[-80:])

        # Load-file shape, as APW writes it.
        load = (seg_v1(b"", 0x00, 8,
                       b"\xF2" + struct.pack("<I", 6) + bytes.fromhex("AD0400600000")
                       + b"\xF1" + struct.pack("<I", 2)
                       + b"\xF5\x02\x00" + struct.pack("<HH", 1, 4)
                       + b"\xF5\x02\xF0" + struct.pack("<HH", 4, 0x0162)
                       + b"\x00", 10)
                + seg_v1(b"~globals", 0x41, 2, b"\xF2" + struct.pack("<I", 2) + b"\x11\x22\x00", 10))
        pl = write("load.s16", load)
        d = run([args.dumpiigs, pl], td)
        lines = d.stdout.splitlines()
        heads = [l.strip() for l in lines if l.strip().startswith("segment ")]
        check("dumpiigs reads both LABLEN 10 segments", d.returncode == 0 and len(heads) == 2
              and "aborted=false" in d.stdout, (d.stderr or "").strip()[-200:] + repr(heads))
        check("dumpiigs: blank SEGNAME, lablen=10", len(heads) > 0 and 'name=""' in heads[0]
              and "lablen=10" in heads[0], repr(heads[:1]))
        check("dumpiigs: SEGNAME `~globals`, KIND $4001", len(heads) > 1
              and 'name="~globals"' in heads[1] and "kind=$4001" in heads[1], repr(heads[1:2]))
        recs = [l.split()[1] for l in lines if l.strip().startswith("+")]
        check("dumpiigs: records LCONST DS cRELOC cRELOC END LCONST END",
              [r for r in recs] == ["$F2", "$F1", "$F5", "$F5", "$00", "$F2", "$00"], repr(recs))
        check("dumpiigs: stale bytes after END not walked", "doAboutItem" not in d.stdout)
        j = run([args.dumpiigs, "--json", pl], td)
        check("dumpiigs --json: not aborted", j.returncode == 0 and '"aborted":false' in j.stdout,
              j.stdout[-120:])

        # A label inside a record is refused, not misread.
        glob = DATA[:-1] + b"\xE6" + b"datum".ljust(10) + b"\x02N\x00" + b"\x00"
        lexp = b"\x01\xAD" + b"\xEB\x02\x83" + b"data".ljust(10) + b"\x00" + b"\x01\x60\x00"
        for tag, obj in (("GLOBAL", seg_v1(b"main", 0, 2, glob, 10)),
                         ("EXPR naming a label", seg_v1(b"main", 0, 4, lexp, 10))):
            p = write("bad.obj", obj)
            r = run([args.linkiigs, p, "-o", os.path.join(td, "bad")], td)
            m = r.stdout + r.stderr
            check(f"linkiigs refuses a {tag} in a LABLEN 10 segment (tool_gap)",
                  r.returncode != 0 and "tool_gap" in m and "names a label" in m, f"rc={r.returncode} {m.strip()[-200:]}")
            d = run([args.dumpiigs, p], td)
            m = d.stdout + d.stderr
            check(f"dumpiigs refuses a {tag} in a LABLEN 10 segment (tool_gap)",
                  "tool_gap" in m and "names a label" in m and "aborted=true" in m, m.strip()[-200:])
        skew = bytearray(seg_v1(b"main", 0, 6, MAIN, 10))
        struct.pack_into("<H", skew, 42, 59)        # DISPDATA as if SEGNAME were Pascal
        p = write("skew.obj", bytes(skew))
        r = run([args.linkiigs, p, "-o", os.path.join(td, "skew")], td)
        check("DISPDATA other than DISPNAME + 10 + LABLEN is refused",
              r.returncode != 0 and "DISPNAME + 10 + LABLEN" in (r.stdout + r.stderr),
              f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-200:]}")
        big = bytearray(seg_v1(b"main", 0, 6, MAIN, 10))
        big[13] = 11
        p = write("l11.obj", bytes(big))
        r = run([args.linkiigs, p, "-o", os.path.join(td, "l11")], td)
        check("LABLEN 11 is refused (the format allows zero to ten)",
              r.returncode != 0 and "LABLEN above 10" in (r.stdout + r.stderr),
              f"rc={r.returncode} {(r.stdout + r.stderr).strip()[-200:]}")

    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS: OMF v1 LABLEN 10 read; labels inside records refused")
    return 0


if __name__ == "__main__":
    sys.exit(main())