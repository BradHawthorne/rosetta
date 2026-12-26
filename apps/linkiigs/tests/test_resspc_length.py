#!/usr/bin/env python3
"""OMF LENGTH includes RESSPC, on input and on output.  Ledger LNK-69.

ORCA/M 2.0 Appendix B (p. 489): RESSPC is the number of zero bytes "at the
end" of the segment; LENGTH is the "total number of bytes occupied by the
segment" in memory.  APW's objects carry it that way (BusyBox UG.ROOT
initGlobals: 56 data bytes, RESSPC 56, LENGTH 112).  The GS/OS 6.0.1
System Loader allocates Header.Length (Segments.a) and zeroes it; it does
not read RESSPC (Loader.Equates "not used").

Two silent wrong-code bugs:
  * input: linkiigs placed the next segment at LENGTH + RESSPC, so APW's
    initGlobals took 168 bytes instead of 112 and every later address moved;
  * output: liblink wrote LENGTH = data bytes and RESSPC on top, so the
    loader allocated the segment short by RESSPC.

Fixture:  main = AD [after] 60   (4 bytes)
          dat  = 11 22 33 44, RESSPC 4, LENGTH 8
          after= EA
`after` must be at 4 + 8 = 12: AD 0C 00 60 11 22 33 44.  A producer whose
LENGTH leaves RESSPC out (LENGTH 4) must still not overlap: also 12.
Linking a 4-byte main + dat (RESSPC last), with either dat, every load
segment must have LENGTH = its bytes + RESSPC = 12, with and without -apw;
before, LENGTH 4 gave a load LENGTH of 8 -- 4 bytes short at run time.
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
    dispname = 44
    dispdata = dispname + len(names)
    h = bytearray(44)
    struct.pack_into("<I", h, 0, dispdata + len(body))   # BYTECNT
    struct.pack_into("<I", h, 4, resspc)                 # RESSPC
    struct.pack_into("<I", h, 8, length)                 # LENGTH
    h[13], h[14], h[15] = 0, 4, 2                        # LABLEN NUMLEN VERSION
    struct.pack_into("<I", h, 16, 0x10000)               # BANKSIZE
    struct.pack_into("<H", h, 34, 1)                     # SEGNUM
    struct.pack_into("<H", h, 40, dispname)
    struct.pack_into("<H", h, 42, dispdata)
    return bytes(h) + names + body


MAIN = segment(b"main", 4, b"\x01\xAD" + b"\xEB\x02\x83" + pstr(b"after") + b"\x00"
               + b"\x01\x60\x00")
MAIN_TAIL = segment(b"main", 4, b"\x04\xAD\x00\x00\x60\x00")
DAT_SPEC = segment(b"dat", 8, b"\x04\x11\x22\x33\x44\x00", resspc=4)   # LENGTH incl.
DAT_SHORT = segment(b"dat", 4, b"\x04\x11\x22\x33\x44\x00", resspc=4)  # LENGTH excl.
AFTER = segment(b"after", 1, b"\x01\xEA\x00")


def load_segments(img: bytes):
    """(name, LENGTH, RESSPC, bytes from CONST/LCONST/DS) per segment."""
    out, off = [], 0
    while off + 44 <= len(img):
        bytecnt, resspc, length = struct.unpack_from("<III", img, off)
        if img[off + 15] != 2 or bytecnt < 44 or off + bytecnt > len(img):
            raise ValueError(f"not a v2 segment at {off:#x}")
        dn, dd = struct.unpack_from("<HH", img, off + 40)
        name = img[off + dn + 11: off + dn + 11 + img[off + dn + 10]].decode("latin-1")
        p, n, end = off + dd, 0, off + bytecnt
        while p < end:
            op = img[p]
            if op == 0:
                break
            if op <= 0xDF:
                n += op; p += 1 + op
            elif op == 0xF2:
                k = struct.unpack_from("<I", img, p + 1)[0]; n += k; p += 5 + k
            elif op == 0xF1:
                n += struct.unpack_from("<I", img, p + 1)[0]; p += 5
            elif op == 0xE2:
                p += 11
            elif op == 0xE3:
                p += 15
            elif op == 0xF5:
                p += 7
            elif op == 0xF6:
                p += 8
            elif op == 0xF7:
                p += 5 + struct.unpack_from("<I", img, p + 1)[0]
            elif op in (0xE6, 0xE7):
                p += 1 + 1 + img[p + 1] + 4
            else:
                n = None
                break
        out.append((name, length, resspc, n))
        off += bytecnt
    return out


def run(cmd, cwd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120,
                          errors="replace", cwd=cwd)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--linkiigs", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        def write(name: str, data: bytes) -> str:
            p = os.path.join(td, name)
            with open(p, "wb") as fh:
                fh.write(data)
            return p

        a, c = write("a.obj", MAIN), write("c.obj", AFTER)
        for tag, dat in (("LENGTH 8 includes RESSPC 4", DAT_SPEC),
                         ("LENGTH 4 leaves RESSPC 4 out", DAT_SHORT)):
            b = write("b.obj", dat)
            out = os.path.join(td, "prog")
            r = run([args.linkiigs, a, b, c, "-o", out], td)
            check(f"[{tag}] links", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
            if r.returncode == 0:
                img = open(out, "rb").read()
                check(f"[{tag}] `after` at 12: AD 0C 00 60 11 22 33 44",
                      bytes.fromhex("AD0C006011223344") in img, img.hex()[-100:])

        t = write("t.obj", MAIN_TAIL)
        for dtag, dat in (("LENGTH 8", DAT_SPEC), ("LENGTH 4", DAT_SHORT)):
          b = write("b.obj", dat)
          for mode in ([], ["-apw"]):
            out = os.path.join(td, "tail")
            r = run([args.linkiigs, *mode, t, b, "-o", out], td)
            label = ("-apw" if mode else "default") + ", dat " + dtag
            check(f"[{label}] main + dat links", r.returncode == 0,
                  (r.stdout + r.stderr).strip()[-200:])
            if r.returncode != 0:
                continue
            try:
                segs = [s for s in load_segments(open(out, "rb").read())
                        if s[0] != "~ExpressLoad"]
            except ValueError as e:
                check(f"[{label}] load file walks", False, str(e))
                continue
            check(f"[{label}] one load segment", len(segs) == 1, repr(segs))
            for name, length, resspc, n in segs:
                check(f"[{label}] {name}: LENGTH = bytes + RESSPC = 12",
                      n is not None and length == n + resspc == 12,
                      f"LENGTH={length} RESSPC={resspc} bytes={n}")

    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS: LENGTH counts RESSPC once, reading and writing")
    return 0


if __name__ == "__main__":
    sys.exit(main())