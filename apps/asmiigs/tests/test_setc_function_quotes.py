#!/usr/bin/env python3
"""SETC keeps the quotes of a value a function returns.  Ledger ASM-177.

`&v SETC '0'` stores the one character 0: a quoted literal's value is its contents (ASM-28).  A macro
parameter substitutes as text, so `&w SETC &Value` with &Value = `'x'` is the literal 'x' and stores x.
But `&r SETC &CONCAT('''','b''')` stores what &CONCAT returns, the three characters 'b'.  SETC stripped
the delimiters from any value that began and ended with a quote, so the function result lost them:
&LEN(&r) was 1, not 3.  Apple's DCI (GSFirmware/Firmware.macros.aii) builds such literals with
&CONCAT and uses them inline, where they were right (ASM-173); stored through SETC they were not.

Checks (a macro M &Value, called with 'x'; each result measured as DC.B &LEN(&r)):
  * `&r SETC &CONCAT('''','b''')` -> 3 (was 1);
  * `&r SETC &CONCAT('''',' ''')` -> 3 (was 1);
  * `&r SETC &s[1:3]` with &s = abcd (a substring is a value too) -> 3;
  * `&r SETC '0'` -> 1, as before (a literal stores its contents);
  * `&r SETC &Value` with &Value 'x' -> 1, as before (a parameter substitutes as text);
  * `&r SETC &CONCAT('a','b')` -> 2, as before.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

T = "\t"
CASES = [("&CONCAT('''','b''')", 3), ("&CONCAT('''',' ''')", 3), ("&s[1:3]", 3), ("'0'", 1),
         ("&Value", 1), ("&CONCAT('a','b')", 2)]


def source() -> str:
    lines = [T + "MACHINE" + T + "M65816", T + "MACRO", T + "M" + T + "&Value",
             T + "LCLC" + T + "&r", T + "LCLC" + T + "&s", "&s" + T + "SETC" + T + "'abcd'"]
    for expr, _ in CASES:
        lines += ["&r" + T + "SETC" + T + expr, T + "DC.B" + T + "&LEN(&r)"]
    lines += [T + "MEND", "main" + T + "PROC", T + "M" + T + "'x'", T + "ENDP", T + "END", ""]
    return "\n".join(lines)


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
    with tempfile.TemporaryDirectory(prefix="asm-setc-") as tmp:
        src = Path(tmp) / "t.aii"
        obj = Path(tmp) / "t.obj"
        src.write_text(source(), encoding="ascii", newline="\n")
        r = subprocess.run([str(a.asmiigs.resolve()), str(src), "-o", str(obj)],
                           capture_output=True, text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stderr + r.stdout).strip()[-200:])
        got = body(obj.read_bytes(), "main") if obj.is_file() else b""
        for i, (expr, want) in enumerate(CASES):
            check(f"&r SETC {expr} -> &LEN {want}", got[i:i + 1] == bytes([want]), got.hex())
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
