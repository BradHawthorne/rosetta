#!/usr/bin/env python3
"""A direct-page/stack load segment has BANKSIZE 0.  Ledger LNK-42.

Every DP/stack segment (KIND type $12) in the shipped GS/OS 6.0.1 disks has BANKSIZE 0:
Disk_1 INSTALLER `~direct` ($4812), Disk_4 ARCHIVER and TEACH `~Direct` ($0012).  Every
other segment except MPW C's `~arrays` has $10000.  The ExpressLoad segment repeats each
segment's header, and Apple's INSTALLER holds 0 there too.  linkiigs wrote $10000 for every
load segment, in the segment header and in the ExpressLoad copy; those were Installer.Load's
last two differences from the shipped file (~direct header +$10, ~ExpressLoad +$B5).

Checks, for an ExpressLoad link and a plain load-file link of `main` + a STACKDP segment:
  - the ~direct header's BANKSIZE is 0;
  - main's BANKSIZE stays $10000;
  - in the ExpressLoad link, ~direct's header copy in ~ExpressLoad has BANKSIZE 0.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

SRC = ("\t\tMACHINE\tM65816\n"
       "Main\t\tPROC\tEXPORT\n\t\trtl\n\t\tENDP\n"
       "Stack\t\tSTACKDP\n\t\tds.b\t256\n\t\tENDP\n\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segments(d: bytes):
    pos = 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc < 0x2C or pos + bc > len(d):
            return
        dn = struct.unpack_from("<H", d, pos + 0x28)[0]
        n = d[pos + dn + 10]
        name = d[pos + dn + 11:pos + dn + 11 + n].decode("latin-1").strip()
        yield name, pos, bc
        pos += bc


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = os.path.abspath(a.asmiigs), os.path.abspath(a.linkiigs)
    with tempfile.TemporaryDirectory(prefix="lnk-dpbank-") as tmp:
        with open(os.path.join(tmp, "s.aii"), "w", encoding="ascii", newline="\n") as fh:
            fh.write(SRC)
        r = subprocess.run([asm, "s.aii", "-o", "s.obj"], cwd=tmp, capture_output=True,
                           text=True, timeout=60)
        if r.returncode:
            check("the fixture assembles", False, (r.stderr + r.stdout).strip()[-200:])
            return 1
        for tag, flags in (("ExpressLoad", ["-E"]), ("plain load file", ["-x"])):
            out = os.path.join(tmp, "out_" + tag.split()[0])
            r = subprocess.run([lnk, "--mpw-library-order", "--loadname-segments", *flags,
                                "--load-file", "s.obj", "-o", out], cwd=tmp,
                               capture_output=True, text=True, timeout=60)
            if r.returncode or not os.path.exists(out):
                check(f"{tag}: links", False, (r.stderr + r.stdout).strip()[-200:])
                continue
            d = open(out, "rb").read()
            segs = {n: (p, bc) for n, p, bc in segments(d)}
            if "~direct" not in segs or "main" not in segs:
                check(f"{tag}: has main and ~direct", False, str(sorted(segs)))
                continue
            bank = lambda n: struct.unpack_from("<I", d, segs[n][0] + 0x10)[0]
            check(f"{tag}: ~direct BANKSIZE is 0", bank("~direct") == 0, f"{bank('~direct'):#x}")
            check(f"{tag}: main BANKSIZE stays $10000", bank("main") == 0x10000,
                  f"{bank('main'):#x}")
            if tag == "ExpressLoad":
                p, bc = segs.get("~ExpressLoad", (None, 0))
                body = d[p:p + bc] if p is not None else b""
                k = body.find(b"\x07~direct")
                ok = k >= 54 + 0x2C
                v = struct.unpack_from("<I", body, k - 54 + 0x10)[0] if ok else None
                check(f"{tag}: ~direct's header copy in ~ExpressLoad has BANKSIZE 0",
                      ok and v == 0, f"{v:#x}" if v is not None else "copy not found")
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
