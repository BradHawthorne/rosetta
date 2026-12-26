#!/usr/bin/env python3
"""A macro declared `NAME.&mod` takes a suffix of any length (`OPCODE.zpg`).  Ledger ASM-175.

GSFirmware/Firmware.macros.aii declares `OPCODE.&mod &opc`, and the Monitor calls it to emit a bare
opcode byte that swallows the next one-byte instruction (GSFirmware/Monitor/SLOT3.C8.CF.aii PICKY):

        JSR     GETCUR
        OPCODE.zpg LDA          ;Skip next PHY      -> $A5
PPICKY  PHY

The parser kept a suffix on a suffix macro's name only when it was one letter (.B .W .L .A, ASM-28),
so `.zpg` went to the operand: &mod was empty, &opc was `.zpg`, the macro took its error branch
(a WRITELN) and wrote nothing.  Every routine after PICKY sat one byte early, so each
`JSR` into them was one less than in Apple's ROM 4 dump ($CF73 against $CF74).

Checks (`OP.&mod &opc` writes '&mod' then '&opc'):
  * `OP.zpg LDA` -> "zpg" "LDA";
  * `OP.zpg<tab>X` -> "zpg" "X";
  * a one-letter suffix, `OP.W Y` -> "W" "Y", as before;
  * no suffix, `OP Z` -> "Z", as before.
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
    T + "MACHINE" + T + "M65816",
    T + "MACRO",
    T + "OP.&mod" + T + "&opc",
    T + "DC.B" + T + "'&mod'",
    T + "DC.B" + T + "'&opc'",
    T + "MEND",
    "main" + T + "PROC",
    T + "OP.zpg LDA" + T + ";Skip next PHY",
    T + "OP.zpg" + T + "X",
    T + "OP.W" + T + "Y",
    T + "OP" + T + "Z",
    T + "ENDP",
    T + "END", ""])

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(data: bytes, want: str) -> bytes:
    """The constant bytes of OMF v2 segment `want` (CONST and LCONST records, past GLOBAL and
    LOCAL, up to the first other record)."""
    pos = 0
    while pos + 0x2C <= len(data):
        bytecnt = struct.unpack_from("<I", data, pos)[0]
        if bytecnt < 0x2C:
            break
        disp = struct.unpack_from("<H", data, pos + 0x28)[0]
        disp_data = struct.unpack_from("<H", data, pos + 0x2A)[0]
        n = data[pos + disp + 10]
        name = data[pos + disp + 11:pos + disp + 11 + n].decode("latin-1")
        if name.upper() == want.upper():
            out, r = b"", pos + disp_data
            while r < pos + bytecnt:
                op = data[r]
                if 0x01 <= op <= 0xDF:
                    out += data[r + 1:r + 1 + op]
                    r += 1 + op
                elif op in (0xE6, 0xEF):   # GLOBAL / LOCAL: name, length(2), type, private
                    r += 1 + 1 + data[r + 1] + 2 + 1 + 1
                elif op == 0xF2:
                    ln = struct.unpack_from("<I", data, r + 1)[0]
                    out += data[r + 5:r + 5 + ln]
                    r += 5 + ln
                else:
                    break
            return out
        pos += bytecnt
    return b""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", type=Path, required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-suffix-") as tmp:
        src = Path(tmp) / "t.aii"
        obj = Path(tmp) / "t.obj"
        src.write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs.resolve()), str(src), "-o", str(obj)],
                           capture_output=True, text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
        got = body(obj.read_bytes(), "main") if obj.is_file() else b""
        check("OP.zpg LDA -> zpg LDA", got.startswith(b"zpgLDA"), repr(got))
        check("OP.zpg<tab>X -> zpg X", got[6:10] == b"zpgX", repr(got))
        check("one-letter suffix unchanged: W Y", got[10:12] == b"WY", repr(got))
        check("no suffix unchanged: Z", got[12:] == b"Z", repr(got))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
