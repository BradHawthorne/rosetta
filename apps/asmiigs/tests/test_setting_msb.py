#!/usr/bin/env python3
"""&SETTING('MSB') reads the MSB setting in force.  Ledger ASM-174.

GSFirmware/Firmware.macros.aii's DCI saves the caller's setting and restores it on the way out:

    &msbset  SETC  &SETTING('MSB')
             ...   MSB OFF / MSB ON
             MSB   &msbset

&SETTING knew STRING, LONGA and LONGI; any other name read the constant OFF.  Under MSB ON every
DCI therefore left MSB OFF, and the next string lost its high bits: the Monitor's
`DC.B 'Under struct''n'` (GSFirmware/Monitor/COPYRIGHT.VCTRS.aii, after `DCI 'Copyright ...'`)
came out $55 $6E ... where Apple's ROM 4 has $D5 $EE ...

Checks (a macro M that saves &SETTING('MSB'), switches MSB OFF, emits, and restores):
  * under MSB ON: the byte after M is $E1 ('a' with the high bit), not $61;
  * under MSB OFF: the byte after M is $61, as before;
  * the byte emitted inside M is $62 both times (MSB OFF inside).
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
    T + "M",
    T + "LCLC" + T + "&m",
    "&m" + T + "SETC" + T + "&SETTING('MSB')",
    T + "MSB" + T + "OFF",
    T + "DC.B" + T + "'b'",
    T + "MSB" + T + "&m",
    T + "MEND",
    "main" + T + "PROC",
    T + "MSB" + T + "ON",
    T + "M",
    T + "DC.B" + T + "'a'",
    T + "MSB" + T + "OFF",
    T + "M",
    T + "DC.B" + T + "'a'",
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
    with tempfile.TemporaryDirectory(prefix="asm-msb-") as tmp:
        src = Path(tmp) / "t.aii"
        obj = Path(tmp) / "t.obj"
        src.write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs.resolve()), str(src), "-o", str(obj)],
                           capture_output=True, text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
        got = body(obj.read_bytes(), "main") if obj.is_file() else b""
        check("MSB ON restored after the macro ($E1)", got[1:2] == b"\xe1", got.hex())
        check("MSB OFF restored after the macro ($61)", got[3:4] == b"\x61", got.hex())
        check("inside the macro MSB is OFF ($62 $62)", got[0:1] == b"\x62" and got[2:3] == b"\x62", got.hex())
        check("four bytes in all", len(got) == 4, got.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
