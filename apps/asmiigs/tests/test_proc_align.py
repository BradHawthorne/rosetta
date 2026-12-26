#!/usr/bin/env python3
"""`name PROC align 256` sets the segment's ALIGN.  Ledger ASM-155.

GS.OS/Drivers/AppleDisk5.25/AppleDisk5.25.src page-aligns its disk-timing
modules (the Disk II nibble loops must not cross a page):

    rdadr16     PROC    align 256
    read16      PROC    align 256
    write16     PROC    align 256
    format16    PROC    align   256

Apple's APPLEDISK5.25 (Disk_1 SYSTEM/DRIVERS) pads with zeros so rdadr16 starts
at $1100 of the load segment.  asmiigs skipped the `align` attribute, every
segment header had ALIGN 0, the modules were packed, and the driver came out 216
bytes short with its timing loops off their pages.

Checks: the PROC's object segment has ALIGN $100 (the one before it keeps 0);
linked, the aligned PROC starts at $100 with zero padding before it; `align`
after `export` and with a comma both parse; so does `align		256`, two tabs
(AppleDisk5.25 `format16 PROC align		256`, which Apple's file starts at $1600).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = ("\t\tMACHINE\tM65816\n"
       "first\t\tPROC\n\t\tLDA\t#1\n\t\tRTL\n\t\tENDP\n"
       "second\t\tPROC\talign 256\n\t\tLDA\t#2\n\t\tRTL\n\t\tENDP\n"
       "third\t\tPROC\tEXPORT,align\t16\n\t\tRTL\n\t\tENDP\n"
       "fourth\tPROC\talign\t\t256\n\t\tRTL\n\t\tENDP\n"
       "\t\tEND\n")

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def segs(path: Path) -> dict[str, tuple[int, int]]:
    """name -> (ALIGN, offset of the first LCONST/CONST byte in the file)."""
    d, out, pos = path.read_bytes(), {}, 0
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        align = struct.unpack_from("<I", d, pos + 28)[0]
        dn = struct.unpack_from("<H", d, pos + 40)[0]
        n = pos + dn + 10
        out[d[n + 1:n + 1 + d[n]].decode("latin-1")] = (align, pos + struct.unpack_from("<H", d, pos + 42)[0])
        pos += bc
    return out


def image(d: bytes) -> bytes:
    """The first segment's memory image: CONST/LCONST/DS, skipping GLOBAL records."""
    pos = struct.unpack_from("<H", d, 42)[0]
    out = bytearray()
    while pos < len(d):
        op = d[pos]
        if op == 0x00:
            break
        if 0x01 <= op <= 0xDF:
            out += d[pos + 1:pos + 1 + op]
            pos += 1 + op
        elif op == 0xF2:
            n = struct.unpack_from("<I", d, pos + 1)[0]
            out += d[pos + 5:pos + 5 + n]
            pos += 5 + n
        elif op == 0xF1:
            out += bytes(struct.unpack_from("<I", d, pos + 1)[0])
            pos += 5
        elif op == 0xE6:
            pos += 1 + 1 + d[pos + 1] + 4
        else:
            break   # relocation records follow the bytes
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--linkiigs", required=True)
    a = ap.parse_args()
    asm, lnk = str(Path(a.asmiigs).resolve()), str(Path(a.linkiigs).resolve())
    with tempfile.TemporaryDirectory(prefix="asm-procalign-") as t:
        tmp = Path(t)
        s, o, out = tmp / "t.aii", tmp / "t.obj", tmp / "t.Load"
        s.write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([asm, str(s), "-o", str(o)], capture_output=True, text=True, timeout=60)
        check("fixture assembles", r.returncode == 0 and o.exists(), (r.stdout + r.stderr).strip()[-200:])
        sg = segs(o) if o.exists() else {}
        got = {k: v[0] for k, v in sg.items()}
        check("object ALIGN: first 0, second $100, third $10, fourth $100",
              (got.get("first"), got.get("second"), got.get("third"), got.get("fourth")) == (0, 0x100, 0x10, 0x100), got)
        r = subprocess.run([lnk, "-x", str(o), "-o", str(out)], capture_output=True, text=True, timeout=60)
        ok = r.returncode == 0 and out.exists()
        check("links", ok, (r.stdout + r.stderr).strip()[-200:])
        if ok:
            d = out.read_bytes()
            body = image(d)
            check("linked: second starts at $100 (A9 02 00 6B), zeros before it",
                  body[:4] == bytes.fromhex("a901006b") and body[4:0x100] == bytes(0xFC)
                  and body[0x100:0x104] == bytes.fromhex("a902006b"), body[:8].hex() + " .. " + body[0x100:0x104].hex())
            check("linked: third starts at $110", body[0x110:0x111] == b"\x6b", body[0x104:0x112].hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
