#!/usr/bin/env python3
"""END inside a LOAD-mapped symbol file ends that file only.  Ledger ASM-149.

MPW's LOAD reads a symbol dump; asmiigs re-assembles the source that dumped it
(`load 'equates.dump'` -> equates.aii).  AppleShare's Equates.aii ends with
`dump ':obj:equates.dump'` / `end`, and END closed the current segment, so
everything the loading file assembled afterwards had no segment and vanished:
Data.aii (`load 'equates.dump'`, then `mydata record export / ds tdata / endr`
and more) produced an empty object where Apple's APPLESHARE.FST holds 1,868
bytes of data, and VolMod.aii's file-level `PanicCount dc.w 0` was dropped.

Checks (x.aii defines template t, 6 bytes, then dump/END; d.aii loads it):
  - d.o's segment `my` holds the data after the LOAD (length 8; since ASM-161
    a file-level data record is its own segment, and the `dc.w` after its
    ENDR stays in it);
  - `my record export / ds t` reserves 6 bytes and `dc.w t.sizeof` is 6;
  - a PROC after the LOAD still assembles into its own segment.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

T = "\t"
X = "\n".join([T + T + "MACHINE" + T + "M65816",
               "t" + T + T + "record" + T + "0", "a" + T + T + "ds.w" + T + "1",
               "b" + T + T + "ds.l" + T + "1", T + T + "endr",
               T + T + "dump" + T + "'x.dump'", T + T + "END", ""])
D = "\n".join([T + T + "load" + T + "'x.dump'",
               "my" + T + T + "record" + T + "export", T + T + "ds" + T + "t", T + T + "endr",
               T + T + "dc.w" + T + "t.sizeof",
               "P" + T + T + "PROC" + T + "EXPORT", T + T + "rts", T + T + "ENDP",
               T + T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(path):
    b = open(path, "rb").read() if os.path.isfile(path) else b""
    out, off = [], 0
    while off + 0x2C <= len(b):
        bc, _res, ln = struct.unpack_from("<III", b, off)
        dn, dd = struct.unpack_from("<HH", b, off + 0x28)
        nm = b[off + dn + 10: off + dd]
        out.append((nm[1:1 + nm[0]].decode("latin-1") if nm else "?", ln, b[off + dd: off + bc]))
        if bc == 0:
            break
        off += bc
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-loadend-") as tmp:
        for n, s in (("x.aii", X), ("d.aii", D)):
            open(os.path.join(tmp, n), "w", encoding="ascii", newline="\n").write(s)
        r = subprocess.run([a.asmiigs, "d.aii", "-o", "d.o"], cwd=tmp, capture_output=True, text=True)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        segs = segments(os.path.join(tmp, "d.o"))
        print("   ", [(n, ln) for n, ln, _ in segs])
        main_seg = next((s for s in segs if s[0] == "my"), ("?", 0, b""))
        check("the data after the LOAD is kept (segment my, length 8)", main_seg[1] == 8, str(main_seg[1]))
        body = main_seg[2]
        check("ds t reserves 6 bytes and dc.w t.sizeof is 6",
              b"\x00" * 6 + b"\x06\x00" in body, body.hex(" "))
        check("the PROC after the LOAD has its own segment (rts)",
              any(n == "P" and ln == 1 for n, ln, _ in segs), str([(n, ln) for n, ln, _ in segs]))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
