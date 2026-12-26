#!/usr/bin/env python3
"""OMF version 2 with fixed-length labels (LABLEN 10) is read.  Ledger L65-21.

L65-20 read LABLEN 1..10 for version 1 only.  LABLEN is not a version 1
field: Merlin 16+'s linker writes version 2 load files with LABLEN 10 (coff
2019's bin/orca, bin/merlin and bin/gno `coff`: a 10-byte SEGNAME `coff`
with no length byte, DISPDATA = DISPNAME + 20), and the GS/OS 6.0.1 Loader
reads SEGNAME by LABLEN whatever the version (Functions.a cont4,
ExpressLoad.a compare_names).  dumpiigs printed that name as `off` plus
garbage: it took the `c` as a length byte.

Checks:
  * dumpiigs reads a coff-shaped version 2 LABLEN 10 load file: name `coff`,
    LCONST / cRELOC / END;
  * a version 2 LABLEN 10 object (no labels in its records) links to the same
    bytes as its LABLEN 0 twin;
  * a GLOBAL in a version 2 LABLEN 10 segment is refused (tool_gap), and a
    DISPDATA other than DISPNAME + 10 + LABLEN is refused.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import tempfile

failures: list[str] = []


def check(label: str, ok: bool, detail: str = "") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def seg_v2(name: bytes, kind: int, length: int, body: bytes, lablen: int,
           dispdata_delta: int = 0) -> bytes:
    load = b"coff      "
    names = load + (name.ljust(lablen, b" ") if lablen else bytes([len(name)]) + name)
    h = bytearray(44)
    struct.pack_into("<I", h, 8, length)
    h[13], h[14], h[15] = lablen, 4, 2
    struct.pack_into("<H", h, 20, kind)
    struct.pack_into("<H", h, 34, 1)
    struct.pack_into("<HH", h, 40, 44, 44 + len(names) + dispdata_delta)
    raw = bytes(h) + names + body
    struct.pack_into("<I", h, 0, len(raw))
    return bytes(h) + names + body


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

        # The coff load file's shape: LCONST, a cRELOC, END.
        load = seg_v2(b"coff", 0x0000, 6,
                      b"\xF2" + struct.pack("<I", 6) + bytes.fromhex("F40000AD0400")
                      + b"\xF5\x01\xF0" + struct.pack("<HH", 1, 3)
                      + b"\x00", 10)
        check("fixture: SEGNAME is 10 bytes, DISPDATA 64",
              struct.unpack_from("<H", load, 42)[0] == 64 and load[54:64] == b"coff      ")
        d = run([args.dumpiigs, write("coff.s16", load)], td)
        heads = [l.strip() for l in d.stdout.splitlines() if l.strip().startswith("segment ")]
        check("dumpiigs names the segment `coff`",
              d.returncode == 0 and len(heads) == 1 and 'name="coff"' in heads[0],
              (d.stdout + d.stderr)[:300])
        check("dumpiigs walks LCONST, cRELOC, END",
              "LCONST" in d.stdout and "cRELOC" in d.stdout and "aborted=false" in d.stdout,
              d.stdout[-300:])

        img = {}
        for lab in (10, 0):
            obj = seg_v2(b"main", 0x0000, 6, MAIN, lab) + seg_v2(b"data", 0x0001, 2, DATA, lab)
            out = os.path.join(td, f"p{lab}")
            r = run([args.linkiigs, write(f"o{lab}.obj", obj), "-o", out], td)
            check(f"v2 LABLEN {lab} object links", r.returncode == 0,
                  (r.stdout + r.stderr).strip()[-200:])
            if r.returncode == 0:
                img[lab] = open(out, "rb").read()
        if 10 in img and 0 in img:
            check("LABLEN 10 and LABLEN 0 twins link to identical bytes", img[10] == img[0],
                  f"{len(img[10])} vs {len(img[0])}")

        glob = b"\xE6\x04main" + b"\x00\x00N\x00" + MAIN
        r = run([args.linkiigs, write("g.obj", seg_v2(b"main", 0, 6, glob, 10)),
                 "-o", os.path.join(td, "g")], td)
        check("GLOBAL in a v2 LABLEN 10 segment is refused",
              r.returncode != 0 and "LABLEN" in (r.stdout + r.stderr),
              (r.stdout + r.stderr).strip()[-200:])
        r = run([args.linkiigs, write("d.obj", seg_v2(b"main", 0, 6, MAIN, 10, 2)),
                 "-o", os.path.join(td, "d")], td)
        check("v2 LABLEN 10 DISPDATA other than DISPNAME + 10 + LABLEN is refused",
              r.returncode != 0 and "DISPDATA" in (r.stdout + r.stderr),
              (r.stdout + r.stderr).strip()[-200:])

    print(f"{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())