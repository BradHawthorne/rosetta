#!/usr/bin/env python3
"""GS.OS/Common/common.equ.src: every equate agrees with Apple's own listing.

GS/OS 6.0.1 archive walk.  The archive ships common.equ.src and
common.equ.src.lst, Apple's MPW IIGS Assembler 1.2 listing of it (21-Mar-94).  Each
equate line of that listing carries the 32-bit value MPW computed.  This test takes
those 308 (name, value) pairs, appends a probe PROC that emits `dc.l name` for each one
to the UNCHANGED Apple source, assembles it with asmiigs and compares the bytes.
No value may differ, and the Apple file must assemble with no diagnostics.

Measured 2026-10-25: 308 of 308 agree; hw.equ.src, driver.equ.src, gsos.macros.src and\nBLaunch.Macros assemble with no diagnostics.  There is no object to compare (an equate file
produces an empty ~MAIN), so the listing is the only shipped counterpart.
"""
from __future__ import annotations

import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ASM = os.environ.get("ASMIIGS_BIN")
SRC_ROOT = os.environ.get("GSOS_SRC")
RX = re.compile(r"^\s+([0-9A-Fa-f]{4}) ([0-9A-Fa-f]{4})\s+\t(\S+)\s+(?i:equ)\s")


def main() -> int:
    if not ASM or not SRC_ROOT:
        print("SKIP: ASMIIGS_BIN / GSOS_SRC not set")
        return 77
    common = Path(SRC_ROOT) / "GS.OS" / "Common"
    src, lst = common / "common.equ.src", common / "common.equ.src.lst"
    if not src.is_file() or not lst.is_file():
        print("SKIP: GS.OS/Common not present")
        return 77
    pairs = []
    for line in lst.read_text(encoding="latin-1").splitlines():
        m = RX.match(line)
        if m:
            pairs.append((m.group(3), int(m.group(1) + m.group(2), 16)))
    if len(pairs) != 308:
        print("FAIL: expected 308 equates in Apple's listing, parsed %d" % len(pairs))
        return 1
    probe = b"\r\nProbe\tPROC\r\n"
    probe += b"".join(b"\tdc.l " + n.encode() + b"\r\n" for n, _ in pairs)
    probe += b"\tENDP\r\n\tEND\r\n"
    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / "probe_src.asm"
        p.write_bytes(src.read_bytes() + probe)
        out = Path(td) / "probe.bin"
        r = subprocess.run(
            [ASM, "--format", "bin", "-I", str(common), "-o", str(out), str(p)],
            capture_output=True, text=True)
        if r.returncode != 0 or r.stdout.strip() or r.stderr.strip():
            print("FAIL: assembler rc=%d, diagnostics:\n%s%s" % (r.returncode, r.stdout, r.stderr))
            return 1
        b = out.read_bytes()
    if len(b) != 4 * len(pairs):
        print("FAIL: probe emitted %d bytes, expected %d" % (len(b), 4 * len(pairs)))
        return 1
    bad = []
    for i, (n, v) in enumerate(pairs):
        got = struct.unpack_from("<I", b, 4 * i)[0]
        if got != v:
            bad.append("%s: Apple $%08X, asmiigs $%08X" % (n, v, got))
    if bad:
        print("FAIL: %d of %d equates differ from Apple's listing:\n  %s" %
              (len(bad), len(pairs), "\n  ".join(bad[:20])))
        return 1
    # The other four unchanged Apple files in GS.OS/Common define only equates and macros,
    # so they assemble to an empty ~MAIN.  No shipped counterpart exists; the gate is a
    # clean assembly (exit 0, no diagnostics).
    for name in ("hw.equ.src", "driver.equ.src", "gsos.macros.src", "BLaunch.Macros"):
        with tempfile.TemporaryDirectory() as td:
            r = subprocess.run(
                [ASM, "-I", str(common), "-o", str(Path(td) / "o.omf"), str(common / name)],
                capture_output=True, text=True)
        if r.returncode != 0 or r.stdout.strip() or r.stderr.strip():
            print("FAIL: %s: rc=%d\n%s%s" % (name, r.returncode, r.stdout, r.stderr))
            return 1
    print("PASS: 308 of 308 common.equ.src equates match Apple's MPW listing; "
          "hw.equ.src, driver.equ.src, gsos.macros.src, BLaunch.Macros assemble clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())