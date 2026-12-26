#!/usr/bin/env python3
"""An &CONCAT argument whose value begins with a space keeps the space.  Ledger ASM-173.

GSFirmware/Firmware.macros.aii's DCI splits a string so that its last character has the high bit
set:

    DC.B  &CONCAT(&string[1:&slen-2],'''')        ; all but the last, MSB OFF
    MSB   ON
    DC.B  &CONCAT('''',&string[&slen-1:2])        ; the last, MSB ON

For `DCI 'Maximum Speed '` the second argument's value is ` '` (the trailing space and the closing
quote).  &CONCAT skipped leading blanks of each argument's VALUE, after substitution, so it
contributed `'` alone, the line became `DC.B ''`, and the space byte ($A0) was never written.
The ROM 3 Control Panel strings (GSFirmware/Monitor/CP.TABLES.aii) lost one byte per such string,
which moved every later address in the Monitor ($FF7600..$FFFFFF) against Apple's ROM 3 image.
The skip belongs to the argument TEXT (`&CONCAT('a', 'b')`), not to the value it produces.

Checks (a macro `T &s` called with `'x '`):
  * `DC.B &CONCAT('''',&s[3:2])` -> $20 (the space);
  * `DC.B &CONCAT('''', 'b''')`, a blank after the comma in the text -> $62, as before;
  * `DC.B &CONCAT('''',&s[2:1],'''')` -> $78, as before;
  * `DC.B &CONCAT(&s[1:2],'''')` -> $78, as before.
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
    T + "T" + T + "&s",
    T + "DC.B" + T + "&CONCAT('''',&s[3:2])",
    T + "DC.B" + T + "&CONCAT('''', 'b''')",
    T + "DC.B" + T + "&CONCAT('''',&s[2:1],'''')",
    T + "DC.B" + T + "&CONCAT(&s[1:2],'''')",
    T + "MEND",
    "main" + T + "PROC",
    T + "T" + T + "'x '",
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
    with tempfile.TemporaryDirectory(prefix="asm-concat-") as tmp:
        src = Path(tmp) / "t.aii"
        obj = Path(tmp) / "t.obj"
        src.write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs.resolve()), str(src), "-o", str(obj)],
                           capture_output=True, text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
        got = body(obj.read_bytes(), "main") if obj.is_file() else b""
        check("value with a leading space keeps it", got[:1] == b"\x20", got.hex())
        check("blank after a comma in the text is still skipped", got[1:2] == b"\x62", got.hex())
        check("other arguments unchanged", got[2:] == b"\x78\x78", got.hex())
        check("four bytes in all", len(got) == 4, got.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
