#!/usr/bin/env python3
"""&SETTING reads the setting in force where the macro expands.  Ledger ASM-106.

Apple's MPW M16.Util (A.U.G/Finder/all.macros) saves and restores the STRING
mode around a Pascal string:

        str     &string
        &sset   SETC &SETTING('STRING')
                STRING PASCAL
                dc.B &string
                STRING &sset

and its pushword takes the PEA path only when `&SETTING('LONGA')='ON'`.
asmiigs answered &SETTING during macro expansion with constants: STRING was
'OFF' (not a STRING mode, so `STRING OFF` left PASCAL on and every later
`dc.b` gained a length byte: GSToolbox/PrintMgr dialogdata.asm grew 25 bytes),
and LONGA/LONGI were always 'ON'.

Checks:
  - `str 'OK'` then `dc.b '4'` emits 02 'O' 'K' '4' (the mode is restored);
  - &SETTING('STRING') reads ASIS, PASCAL and C after each STRING directive;
  - under LONGA OFF, &SETTING('LONGA') is 'OFF'; under LONGA ON, 'ON'
    (LONGI likewise).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SRC = """\t\tMACHINE\tM65816
\t\tMACRO
\t\tstr\t&string
\t\tlclc\t&sset
&sset\tSETC\t&SETTING('STRING')
\t\tSTRING\tPASCAL
\t\tdc.B\t&string
\t\tSTRING\t&sset
\t\tMEND
\t\tMACRO
\t\tshowS
\t\tIF &SETTING('STRING')='ON' THEN
\t\tdc.b\t1
\t\tELSEIF &SETTING('STRING')='OFF' THEN
\t\tdc.b\t0
\t\tELSEIF &SETTING('STRING')='ASIS' THEN
\t\tdc.b\t$A0
\t\tELSEIF &SETTING('STRING')='PASCAL' THEN
\t\tdc.b\t$A1
\t\tELSEIF &SETTING('STRING')='C' THEN
\t\tdc.b\t$A2
\t\tELSE
\t\tdc.b\t$EE
\t\tENDIF
\t\tMEND
\t\tMACRO
\t\tshowA
\t\tIF &SETTING('LONGA')='ON' THEN
\t\tdc.b\t1
\t\tELSEIF &SETTING('LONGA')='OFF' THEN
\t\tdc.b\t0
\t\tELSEIF &SETTING('LONGA')='ASIS' THEN
\t\tdc.b\t$A0
\t\tELSEIF &SETTING('LONGA')='PASCAL' THEN
\t\tdc.b\t$A1
\t\tELSEIF &SETTING('LONGA')='C' THEN
\t\tdc.b\t$A2
\t\tELSE
\t\tdc.b\t$EE
\t\tENDIF
\t\tMEND
\t\tMACRO
\t\tshowI
\t\tIF &SETTING('LONGI')='ON' THEN
\t\tdc.b\t1
\t\tELSEIF &SETTING('LONGI')='OFF' THEN
\t\tdc.b\t0
\t\tELSEIF &SETTING('LONGI')='ASIS' THEN
\t\tdc.b\t$A0
\t\tELSEIF &SETTING('LONGI')='PASCAL' THEN
\t\tdc.b\t$A1
\t\tELSEIF &SETTING('LONGI')='C' THEN
\t\tdc.b\t$A2
\t\tELSE
\t\tdc.b\t$EE
\t\tENDIF
\t\tMEND
main\t\tPROC
\t\tstr\t'OK'
\t\tdc.b\t'4'
\t\tshowS
\t\tSTRING\tPASCAL
\t\tshowS
\t\tSTRING\tC
\t\tshowS
\t\tSTRING\tASIS
\t\tLONGA\tOFF
\t\tLONGI\tOFF
\t\tshowA
\t\tshowI
\t\tLONGA\tON
\t\tLONGI\tON
\t\tshowA
\t\tshowI
\t\tENDP
\t\tEND
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def lconst(path: Path) -> bytes:
    """Concatenated LCONST/CONST bytes of every segment, in file order."""
    d, pos, out = path.read_bytes(), 0, bytearray()
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        i, end = pos + struct.unpack_from("<H", d, pos + 0x2A)[0], pos + bc
        while i < end:
            op = d[i]
            if op == 0x00:
                break
            if op == 0xF2:
                ln = struct.unpack_from("<I", d, i + 1)[0]
                out += d[i + 5:i + 5 + ln]
                i += 5 + ln
            elif 0x01 <= op <= 0xDF:
                out += d[i + 1:i + 1 + op]
                i += 1 + op
            elif op in (0xE6, 0xEF):            # GLOBAL / LOCAL: name, len(2), type, private
                i += 1 + 1 + d[i + 1] + 4
            else:
                break
        pos += bc
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-setting-") as t:
        tmp = Path(t)
        (tmp / "s.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(Path(a.asmiigs).resolve()), "s.aii", "-o", "s.obj"], cwd=tmp,
                           capture_output=True, text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        b = lconst(tmp / "s.obj") if (tmp / "s.obj").exists() else b""
        check("str 'OK' then dc.b '4': 02 4F 4B 34 (STRING mode restored)", b[:4] == b"\x02OK4", b[:4].hex())
        check("&SETTING('STRING') reads ASIS, PASCAL, C", b[4:7] == b"\xA0\xA1\xA2", b[4:7].hex())
        check("LONGA OFF / LONGI OFF read 'OFF'", b[7:9] == b"\x00\x00", b[7:9].hex())
        check("LONGA ON / LONGI ON read 'ON'", b[9:11] == b"\x01\x01", b[9:11].hex())
        check("11 bytes in all", len(b) == 11, len(b))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
