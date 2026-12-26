#!/usr/bin/env python3
"""DC.P and DC.P2: Rosetta Pascal-string aliases of PSTR and PSTR2.  Bytes checked.

CI run 49703091195, Unit Tests job: apps/asmiigs/tests/unit/32_dc_p2_pstr2.asm failed
with "DC: unsupported or malformed item at `.P \"Hello\"` (tool_gap, ledger ASM-210)".
The directive table already maps DC.P to PSTR and DC.P2 to PSTR2, but the parser
folded only .B/.W/.L/.A into a directive mnemonic, so the suffix reached the DC
operand reader.

DC.P and DC.P2 are Rosetta extensions (the unit test header says so; CHANGELOG
v2.1.0 lists DC.P2/PSTR2).  ORCA/M 2.0 Assembler Reference pp. 320-323 defines DC
items as an optional repeat count, a type letter (I, A, R, S, H, B, C, F) and a
quoted value; there is no DC.P there, and ORCA writes a Pascal string as a count
byte plus characters (its DW).

Format: DC.P emits one length byte then the characters; DC.P2 emits a two-byte
little-endian length then the characters.  Checks: the unit test file's bytes,
lower case, single quotes, the empty string, PSTR/PSTR2 agreement, a length over
255 in DC.P2, the 255-byte DC.P limit, and that DC.P2X is still refused.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile

T = "\t"
failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


def body(lines: list[str]) -> str:
    return "\n".join([T + T + "ORG" + T + "$2000"] + [(l if l.startswith("str") else T + T + l) for l in lines] + [T + T + "END", ""])


def p1(s: bytes) -> bytes:
    return bytes([len(s)]) + s


def p2(s: bytes) -> bytes:
    return len(s).to_bytes(2, "little") + s


LONG = b"This is a longer test string"
CASES = [
    ("unit test 32", ['str1' + T + 'DC.P "Hello"', 'str2' + T + 'DC.P2 "World"',
                      'str3' + T + 'DC.P2 "This is a longer test string"'],
     p1(b"Hello") + p2(b"World") + p2(LONG)),
    ("lower case", ['dc.p "Hi"', 'dc.p2 "Hi"'], p1(b"Hi") + p2(b"Hi")),
    ("single quotes", ["DC.P 'Hi'", "DC.P2 'Hi'"], p1(b"Hi") + p2(b"Hi")),
    ("empty strings", ['DC.P ""', 'DC.P2 ""'], b"\x00\x00\x00"),
    ("agrees with PSTR/PSTR2", ['PSTR "Hello"', 'DC.P "Hello"', 'PSTR2 "World"', 'DC.P2 "World"'],
     p1(b"Hello") * 2 + p2(b"World") * 2),
    ("DC.P2 length over 255", ['DC.P2 "' + "x" * 300 + '"'], p2(b"x" * 300)),
    ("DC.P 255 bytes", ['DC.P "' + "y" * 255 + '"'], p1(b"y" * 255)),
]
REFUSED = [
    ("DC.P over 255 bytes", ['DC.P "' + "y" * 256 + '"']),
    ("DC.P2X is not DC.P2", ['DC.P2X "a"']),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--unit-dir", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "unit"))
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="asm-dcp-") as tmp:
        def asm(src: str, name: str):
            open(os.path.join(tmp, name + ".asm"), "w", encoding="ascii", newline="\n").write(src)
            out = os.path.join(tmp, name + ".bin")
            if os.path.exists(out):
                os.remove(out)
            r = subprocess.run([a.asmiigs, "--format", "bin", "-o", name + ".bin", name + ".asm"],
                               cwd=tmp, capture_output=True, text=True)
            data = open(out, "rb").read() if os.path.isfile(out) else b""
            return r, data

        unit = os.path.join(a.unit_dir, "32_dc_p2_pstr2.asm")
        if os.path.isfile(unit):
            r, data = asm(open(unit, encoding="latin-1").read(), "unit32")
            want = p1(b"Hello") + p2(b"World") + p2(LONG)
            check("unit/32_dc_p2_pstr2.asm assembles to the documented bytes",
                  r.returncode == 0 and data == want,
                  f"rc={r.returncode} got={data.hex(' ')} want={want.hex(' ')}")
        else:
            check("unit/32_dc_p2_pstr2.asm present", False, unit)

        for i, (label, lines, want) in enumerate(CASES):
            r, data = asm(body(lines), f"c{i}")
            check(label, r.returncode == 0 and data == want,
                  f"rc={r.returncode} got={data[:64].hex(' ')} want={want[:64].hex(' ')}")
        for i, (label, lines) in enumerate(REFUSED):
            r, _ = asm(body(lines), f"r{i}")
            check(label + " is refused", r.returncode != 0, f"rc={r.returncode}")
    print(f"{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
