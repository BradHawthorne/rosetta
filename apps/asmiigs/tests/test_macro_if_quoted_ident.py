#!/usr/bin/env python3
"""A macro IF comparing an identifier with a quoted string compares text.  Ledger ASM-107.

GSToolbox/DialogMgr/special.macros:

        moveword &from,&to1,&to2
        ...
        .zeropage
                IF  &to1='0'    GOTO .b
        &lab    ldy #&to1
                lda &from,y
                ...
        .b
        &lab    lda &from

dialog.asm writes `movelong [<ItemDescr],DefProcParm,<defproc` with DefProcParm
EQU 0.  Apple's shipped SYSTEM/TOOLS/TOOL021 has `ldy #0 / lda [<ItemDescr],y`:
the text DefProcParm is not the string '0'.  asmiigs replaced the bare
identifier with its value, 0, which then equalled the quoted '0', so it took
`.b` and emitted `lda [<ItemDescr]`: 3 bytes short at each of the two sites,
and every later routine moved.

Checks:
  - `m Zero` (Zero EQU 0) takes the `ldy #` path (A0 00 00);
  - `m 0` still takes the short path (the literal text 0 is the string '0');
  - an unquoted comparison still reads the symbol's value (`IF Zero=0`);
  - `both short` with `short` also a symbol: neither side is read as a value,
    so `IF &l='short'` holds (GSToolbox/NoteSynth Note.Macros `both short`).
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
\t\tm\t&to1
\t\tIF &to1='0' GOTO .b
\t\tdc.b\t$A0
\t\tMEXIT
.b
\t\tdc.b\t$B0
\t\tMEND
\t\tMACRO
\t\tn\t&v
\t\tIF &v=0 GOTO .z
\t\tdc.b\t$EE
\t\tMEXIT
.z
\t\tdc.b\t$C0
\t\tMEND
\t\tMACRO
&lab\t\tboth\t&l
\t\tIF &l='short' GOTO .a
\t\tdc.b\t$DE
\t\tMEXIT
.a
\t\tdc.b\t$D0
\t\tMEND
Zero\t\tEQU\t0
short\t\tEQU\t5
main\t\tPROC
\t\tm\tZero
\t\tm\t0
\t\tn\tZero
\t\tboth\tshort
\t\tENDP
\t\tEND
"""

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def data(path: Path) -> bytes:
    d, pos, out = path.read_bytes(), 0, bytearray()
    while pos + 0x2C <= len(d):
        bc = struct.unpack_from("<I", d, pos)[0]
        if bc == 0 or bc > len(d) - pos:
            break
        i, end = pos + struct.unpack_from("<H", d, pos + 0x2A)[0], pos + bc
        while i < end and d[i] != 0x00:
            op = d[i]
            if op == 0xF2:
                ln = struct.unpack_from("<I", d, i + 1)[0]
                out += d[i + 5:i + 5 + ln]
                i += 5 + ln
            elif 0x01 <= op <= 0xDF:
                out += d[i + 1:i + 1 + op]
                i += 1 + op
            elif op in (0xE6, 0xEF):
                i += 2 + d[i + 1] + 4
            else:
                break
        pos += bc
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-if-quoted-") as t:
        tmp = Path(t)
        (tmp / "s.aii").write_text(SRC, encoding="ascii", newline="\n")
        r = subprocess.run([str(Path(a.asmiigs).resolve()), "s.aii", "-o", "s.obj"], cwd=tmp,
                           capture_output=True, text=True, timeout=60)
        check("assembles", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        b = data(tmp / "s.obj") if (tmp / "s.obj").exists() else b""
        check("m Zero: identifier text is not '0' (A0)", b[0:1] == b"\xA0", b.hex())
        check("m 0: literal 0 is '0' (B0, unchanged)", b[1:2] == b"\xB0", b.hex())
        check("n Zero: unquoted IF Zero=0 reads the value (C0, unchanged)", b[2:3] == b"\xC0", b.hex())
        check("both short (short EQU 5): 'short' = 'short' as text (D0; NoteSynth Note.Macros)",
              b[3:4] == b"\xD0", b.hex())
        check("4 bytes in all", len(b) == 4, len(b))
    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
