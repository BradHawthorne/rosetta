#!/usr/bin/env python3
"""A segment name is a symbol for a bare reference too.  Ledger LNK-68.

liblink turns an EXPR whose whole expression is one label into an
extern_ref; the linker resolved those through the symbol table only.  Any
other expression resolved the same name as a segment name as well (LNK-23).
So a label meant two things depending on the record's shape.  Apple's
BusyBox (APW 1.0) references its segment `drawThisWindow` four times: the
two shifted PEA halves linked, and the two bare `DC A` words were
"Undefined symbol 'drawThisWindow'".

ORCA/APW semantics: ORCA Linker 2.0.3 pass1.asm DoPass1 calls DefineSegment
for every segment -- "put the segment in the symbol table".  APW objects
carry no GLOBAL for a segment name; the linker supplies it.

The fixture is that shape with no GLOBAL records at all:

    file a, segment main :  AD [other]  60 [other >> 16]
    file b, segment other:  EA EA

main is 6 bytes, so other is at 6: the image must read AD 06 00 60 00 00 EA EA.
An ambiguous name (two public segments called `other` in two other files)
still fails the link, loudly.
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


def segment(name: bytes, length: int, body: bytes, kind: int = 0) -> bytes:
    names = b" " * 10 + pstr(name)
    dispname = 44
    dispdata = dispname + len(names)
    h = bytearray(44)
    struct.pack_into("<I", h, 0, dispdata + len(body))   # BYTECNT
    struct.pack_into("<I", h, 8, length)                 # LENGTH
    h[13], h[14], h[15] = 0, 4, 2                        # LABLEN NUMLEN VERSION
    struct.pack_into("<I", h, 16, 0x10000)               # BANKSIZE
    struct.pack_into("<H", h, 20, kind)                  # KIND
    struct.pack_into("<H", h, 34, 1)                     # SEGNUM
    struct.pack_into("<H", h, 40, dispname)
    struct.pack_into("<H", h, 42, dispdata)
    return bytes(h) + names + body


def label(n: bytes) -> bytes:
    return b"\x83" + pstr(n)


MAIN = segment(b"main", 6,
               b"\x01\xAD"
               + b"\xEB\x02" + label(b"other") + b"\x00"                     # bare
               + b"\x01\x60"
               + b"\xEB\x02" + label(b"other")
               + b"\x81" + struct.pack("<i", -16) + b"\x07\x00"           # >> 16
               + b"\x00")
OTHER = segment(b"other", 2, b"\x02\xEA\xEA\x00")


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

        a, b = write("a.obj", MAIN), write("b.obj", OTHER)
        out = os.path.join(td, "prog")
        r = run([args.linkiigs, a, b, "-o", out], td)
        msg = (r.stdout + r.stderr).strip()
        check("a bare EXPR naming another file's segment links", r.returncode == 0,
              msg[-200:])
        if r.returncode == 0:
            img = open(out, "rb").read()
            check("bytes: AD 06 00 60 00 00 EA EA (bare and shifted both = segment `other`)",
                  bytes.fromhex("AD06006000 00EAEA".replace(" ", "")) in img, img.hex()[-120:])

        c = write("c.obj", OTHER)
        r = run([args.linkiigs, a, b, c, "-o", os.path.join(td, "amb")], td)
        msg = (r.stdout + r.stderr)
        check("an ambiguous segment name (two public `other`) still fails, naming it",
              r.returncode != 0 and "other" in msg, f"rc={r.returncode} {msg.strip()[-200:]}")

    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS: a segment name resolves the same for a bare and a shifted reference")
    return 0


if __name__ == "__main__":
    sys.exit(main())