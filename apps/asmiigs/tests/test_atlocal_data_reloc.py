#!/usr/bin/env python3
"""A data directive's reference to an @-local label is relocatable.  Ledger ASM-131.

A.U.G/Installer/Data.asm:428-433 (segment Main, GlobalData PROC):

    GetPfxParms	dc.w 0002	; pCount
    	ds.w 1	; prefixNum
    	dc.l @1	; prefix
    @1
    	Export GetPfxName
    GetPfxName	ds.b 64

Apple's Installer has a 3-byte SUPER relocation at Main $4CAB with the value $4CAF, the
address of GetPfxName.  asmiigs emitted the right offset with no relocation record, so the
loaded pointer was the offset, not the address.  An instruction operand (`lda >@1`,
`pea @1`) was relocated already: its expression context sets `atlocal_reloc`; the data
directive's did not.  For the same reason `dc.w @1-Start` was refused: @1 was absolute and
Start relocatable, so the terms did not cancel.

Checks (one PROC, so the object holds one cRELOC per relocatable field):
  - `dc.w @1`, `dc.l @1` and `dc.l @1+2` each carry a cRELOC with the label's offset;
  - `dc.l Name` (a plain label) is relocated, as before;
  - `dc.w @1-Start`, a difference of two labels, assembles and stays absolute;
  - the Installer's form (a label-only `@1` line followed by `Export`) is relocated.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

HEAD = "\t\tMACHINE\tM65816\n\t\tSeg\t'Main'\n"
TAIL = "\t\tENDP\n\t\tEND\n"
FIELDS = (HEAD + "Code\t\tPROC\n"
          "Start\t\tnop\n"          # 0
          "\t\tdc.w\t@1\n"          # 1
          "\t\tdc.l\t@1\n"          # 3
          "\t\tdc.l\t@1+2\n"        # 7
          "\t\tdc.l\tName\n"        # B
          "@1\t\tnop\n"             # F
          "Name\t\tnop\n"           # 10
          + TAIL)
DIFF = (HEAD + "Code\t\tPROC\n"
        "Start\t\tnop\n"            # 0
        "\t\tdc.w\t@1-Start\n"      # 1
        "@1\t\tnop\n"               # 3
        + TAIL)
# Install.asm `dc.w @Top,@Left,@Bottom,@Right` names @-local EQUATES: absolute.
EQUATE = (HEAD + "Code\t\tPROC\n"
          "Start\t\tnop\n"          # 0
          "@Top\t\tequ\t10\n"
          "\t\tdc.w\t@Top\n"        # 1
          "\t\tdc.l\t@Top\n"        # 3
          + TAIL)
INSTALLER = (HEAD + "GlobalData\tPROC\n"
             "\t\tExport\tGetPfxParms\n"
             "GetPfxParms\tdc.w\t0002\n"   # 0
             "\t\tds.w\t1\n"               # 2
             "\t\tdc.l\t@1\n"              # 4
             "@1\n"
             "\t\tExport\tGetPfxName\n"
             "GetPfxName\tds.b\t64\n"      # 8
             + TAIL)

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def creloc(size: int, offset: int, value: int) -> bytes:
    """cRELOC: $F5, field size, shift 0, 16-bit offset, 16-bit value."""
    return bytes([0xF5, size, 0, offset & 0xFF, offset >> 8, value & 0xFF, value >> 8])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    asm = os.path.abspath(ap.parse_args().asmiigs)
    with tempfile.TemporaryDirectory(prefix="asm-atreloc-") as tmp:
        def build(text: str, tag: str):
            with open(os.path.join(tmp, tag + ".aii"), "w", encoding="ascii", newline="\n") as fh:
                fh.write(text)
            r = subprocess.run([asm, tag + ".aii", "-o", tag + ".obj"], cwd=tmp,
                               capture_output=True, text=True, timeout=60)
            out = os.path.join(tmp, tag + ".obj")
            if r.returncode or not os.path.exists(out):
                return None, (r.stderr + r.stdout).strip()[-200:]
            return open(out, "rb").read(), ""

        obj, err = build(FIELDS, "fields")
        if obj is None:
            check("the field fixture assembles", False, err)
        else:
            check("`dc.w @1` is relocated", creloc(2, 0x01, 0x0F) in obj)
            check("`dc.l @1` is relocated", creloc(4, 0x03, 0x0F) in obj)
            check("`dc.l @1+2` is relocated with its addend", creloc(4, 0x07, 0x11) in obj)
            check("`dc.l Name` is relocated", creloc(4, 0x0B, 0x10) in obj)
        obj, err = build(DIFF, "diff")
        if obj is None:
            check("`dc.w @1-Start` assembles", False, err)
        else:
            check("`dc.w @1-Start` stays absolute",
                  not any(bytes([0xF5, sz, 0, 0x01, 0x00]) in obj for sz in (1, 2, 3, 4)))
        obj, err = build(EQUATE, "equate")
        if obj is None:
            check("the @-equate fixture assembles", False, err)
        else:
            check("an @-local equate in `dc.w`/`dc.l` stays absolute",
                  b"\xf5" not in obj[obj.find(b"Code"):] and b"\x0a\x00\x0a\x00\x00\x00" in obj)
        obj, err = build(INSTALLER, "installer")
        if obj is None:
            check("the Installer fixture assembles", False, err)
        else:
            check("Data.asm:430 `dc.l @1` before `Export GetPfxName` is relocated",
                  creloc(4, 0x04, 0x08) in obj)
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
