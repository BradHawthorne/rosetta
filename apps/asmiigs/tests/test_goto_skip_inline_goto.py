#!/usr/bin/env python3
"""Ledger ASM-171: an `IF c GOTO .l` met while an earlier GOTO skips is not executed.

GS/OS 6.0.1's Debugger/debug.aii, at ThisIsRam=2 (debug.make), has

    If ThisIsRAM = 2 goto .ApplSTART      ; line 607
    ...
    If ThisIsRAM <> 1 goto .DontRemove    ; line 641
    ...
.DontRemove                               ; line 653
    ...
.ApplSTART                                ; line 1717

asmiigs evaluated line 641 inside the skip, retargeted it to .DontRemove, and
assembled lines 654-1716: the object imported romstart, which the skipped line
609 defines, and the link stopped there.

Checks (the same source, -D ThisIsRAM=0, 1, 2):
  - 0: dc.b 1, 3, 4 (the inner GOTO is taken);
  - 1: dc.b 1, 2, 3, 4 (neither is taken);
  - 2: dc.b 4 only (the outer skip runs to .ApplSTART).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
SRC = "\n".join([
    T + T + "MACHINE" + T + "M65816",
    "main" + T + T + "PROC",
    T + "If ThisIsRAM = 2 goto .ApplSTART",
    T + "dc.b 1",
    T + "If ThisIsRAM <> 1 goto .DontRemove",
    T + "dc.b 2",
    ".DontRemove",
    T + "dc.b 3",
    ".ApplSTART",
    T + "dc.b 4",
    T + T + "ENDP",
    T + T + "END", ""])
WANT = {0: bytes([1, 3, 4]), 1: bytes([1, 2, 3, 4]), 2: bytes([4])}

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(data: bytes) -> bytes:
    """LCONST bytes of the first segment that has any (skips GLOBAL/LOCAL)."""
    pos = 0
    while pos + 0x2C <= len(data):
        bc = struct.unpack_from("<I", data, pos)[0]
        if bc < 0x2C or bc > len(data) - pos:
            break
        out, p = bytearray(), pos + struct.unpack_from("<H", data, pos + 0x2A)[0]
        while p < pos + bc and data[p] != 0:
            op = data[p]
            if op <= 0xDF:
                out += data[p + 1:p + 1 + op]
                p += 1 + op
            elif op == 0xF2:
                k = struct.unpack_from("<I", data, p + 1)[0]
                out += data[p + 5:p + 5 + k]
                p += 5 + k
            elif op in (0xE6, 0xEF):
                p += 2 + data[p + 1] + 4
            else:
                break
        if out:
            return bytes(out)
        pos += bc
    return b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-gotoskip-") as tmp:
        cwd = Path(tmp)
        (cwd / "g.aii").write_bytes(SRC.encode("ascii"))
        for v, want in WANT.items():
            out = f"g{v}.o"
            r = subprocess.run([str(a.asmiigs), "-D", f"ThisIsRAM={v}", "g.aii", "-o", out],
                               cwd=cwd, capture_output=True, text=True)
            check(f"ThisIsRAM={v} assembles", r.returncode == 0,
                  (r.stdout + r.stderr).strip()[-200:])
            got = body((cwd / out).read_bytes()) if (cwd / out).is_file() else b""
            check(f"ThisIsRAM={v} emits {want.hex(' ')}", got == want, got.hex(" "))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
