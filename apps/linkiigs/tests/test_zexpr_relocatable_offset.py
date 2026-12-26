#!/usr/bin/env python3
"""A relocatable ZEXPR links as its offset in the output segment.  Ledger LNK-61.

ORCA Linker's ZExpr refuses any relocatable value, and linkiigs did too.
Apple's MPW link of GS/OS 6.0.1's SCSI.MANAGER took one: SCSIM.Misc's
`sta <cyareg_hold` / `lda <cyareg_hold` (an import, a dc.b in SCSIM.Variables)
read $97, its offset in the driver's one load segment, each with a one-byte
cRELOC; `lda <...` at $06AB reads $77 the same way.  make.SCSImanager failed
with "ZEXPR ($EC) requires an absolute 1-byte value".

Checks (`lda <bp` / `sta <bp` with bp imported, a dc.w $20 bytes into module
Q, linked after main's 5 bytes):
  - with --load-file the operands read $25, each with a one-byte cRELOC
    whose value is $25;
  - the default link writes $25 too;
  - bp past $FF in the segment is refused, and no image is written;
  - bp in another load segment (-lseg) is refused, and no image is written.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

USER = """         MACHINE M65816
P        PROC
         IMPORT bp
         lda   <bp
         sta   <bp
         rtl
         ENDP
         END
"""
LABEL = """         MACHINE M65816
Q        PROC
         EXPORT bp
         ds.b  $%X
bp       dc.w  0
         rtl
         ENDP
         END
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def first_segment(data: bytes):
    """(code, [(size, shift, offset, value) for each cRELOC]) of the first segment."""
    if len(data) < 0x2C:
        return b"", []
    bc = struct.unpack_from("<I", data, 0)[0]
    p = struct.unpack_from("<H", data, 0x2A)[0]
    code, relocs = bytearray(), []
    while p < bc and data[p] != 0:
        op = data[p]
        if op == 0xF2:
            k = struct.unpack_from("<I", data, p + 1)[0]
            code += data[p + 5:p + 5 + k]
            p += 5 + k
        elif op <= 0xDF:
            code += data[p + 1:p + 1 + op]
            p += 1 + op
        elif op == 0xF5:
            relocs.append((data[p + 1], data[p + 2]) + struct.unpack_from("<HH", data, p + 3))
            p += 7
        elif op == 0xF7:
            p += 5 + struct.unpack_from("<I", data, p + 1)[0]
        else:
            break
    return bytes(code), relocs


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    ap.add_argument("--linkiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="lnk-zexpr-") as tmp:
        cwd = Path(tmp)
        for name, text in (("u", USER), ("near", LABEL % 0x20), ("far", LABEL % 0x100)):
            (cwd / f"{name}.s").write_text(text, encoding="ascii", newline="\n")
            r = subprocess.run([str(a.asmiigs), f"{name}.s", "-o", f"{name}.o"], cwd=cwd,
                               capture_output=True, text=True)
            check(f"{name}.s assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])

        def link(*args: str, out: str):
            return subprocess.run([str(a.linkiigs), *args, "-o", out], cwd=cwd,
                                  capture_output=True, text=True)

        r = link("--load-file", "u.o", "near.o", out="lf")
        code, relocs = first_segment((cwd / "lf").read_bytes()) if (cwd / "lf").is_file() \
            else (b"", [])
        check("--load-file links", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        check("lda <bp / sta <bp read $25", code[:4] == bytes.fromhex("a5 25 85 25"),
              code[:6].hex(" "))
        check("each has a one-byte cRELOC of $25",
              sorted(relocs) == [(1, 0, 1, 0x25), (1, 0, 3, 0x25)], str(relocs))

        r = link("u.o", "near.o", out="df")
        data = (cwd / "df").read_bytes() if (cwd / "df").is_file() else b""
        check("the default link writes $25",
              r.returncode == 0 and bytes.fromhex("a5 25 85 25 6b") in data,
              (r.stdout + r.stderr).strip()[-200:])

        for why, args, out in (("bp past $FF", ("--load-file", "u.o", "far.o"), "far"),
                               ("bp in another load segment",
                                ("u.o", "-lseg", "OTHER", "near.o"), "seg")):
            r = link(*args, out=out)
            msg = r.stdout + r.stderr
            check(f"{why} is refused", r.returncode != 0 and "ZEXPR" in msg
                  and not (cwd / out).exists(), msg.strip()[-200:])
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
