#!/usr/bin/env python3
"""Foreign GLOBAL/LOCAL symbols use logical offsets, not a fabricated zero.

Build the records directly from the OMF layout so the assembler's GEQU writer
cannot conceal a broken dumper. Exercise every record that advances the logical
offset, both text and JSON output, legacy value fields, and segment resets.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile


def u32(value: int) -> bytes:
    return struct.pack("<I", value)


def symbol(name: str, opcode: int = 0xE6, legacy: int | None = None) -> bytes:
    tail = b"\0\0N\0" if legacy is None else b"N\0" + u32(legacy)[:3]
    return bytes((opcode, len(name))) + name.encode("ascii") + tail


def segment(name: str, body: bytes, number: int) -> bytes:
    header = bytearray(55 + len(name))
    struct.pack_into("<I", header, 0, len(header) + len(body) + 1)
    struct.pack_into("<I", header, 8, 48)
    header[14:16] = b"\x04\x02"
    struct.pack_into("<I", header, 16, 0x10000)
    struct.pack_into("<H", header, 34, number)
    struct.pack_into("<HH", header, 40, 44, len(header))
    header[54:] = bytes((len(name),)) + name.encode("ascii")
    return header + body + b"\0"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dumpiigs", type=Path, required=True)
    args = ap.parse_args()
    body = b"\x03\xea\xea\xea" + symbol("after_const")
    body += b"\xf2" + u32(10) + b"\xea" * 10 + symbol("after_lconst", 0xEF)
    body += b"\xf1" + u32(5) + symbol("after_ds")
    body += b"\xe0" + u32(16) + symbol("after_align")
    body += b"\xeb\x03\x81" + u32(1) + b"\0" + symbol("after_expr")
    body += b"\xf3\x04\x81" + u32(2) + b"\0" + symbol("after_lexpr")
    body += b"\xe8" + u32(9) + symbol("after_mem", 0xEF)
    legacy = b"\x02\xea\xea" + symbol("legacy", legacy=0x123456)
    reset = b"\x01\xea" + symbol("reset")
    expected = {"after_const": 3, "after_lconst": 13, "after_ds": 18,
                "after_align": 32, "after_expr": 35, "after_lexpr": 39,
                "after_mem": 48, "legacy": 0x123456, "reset": 1}
    fixture = segment("POSITIONAL", body, 1) + segment("LEGACY", legacy, 2)
    fixture += segment("RESET", reset, 3)
    origins = [2, 0x8300, 0]
    relative = b""
    for i, origin in enumerate(origins):
        relative += b"\xee\x02" + u32(origin) + b"\x87" + u32(7) + b"\0"
        relative += symbol(f"after_relative_{i}")
        expected[f"after_relative_{i}"] = (i + 1) * 2
    fixture += segment("RELATIVE", relative, 4)
    failures = []
    with tempfile.TemporaryDirectory(prefix="dump-positional-") as td:
        path = Path(td) / "symbols.omf"
        path.write_bytes(fixture)
        for mode in ([], ["--json"]):
            result = subprocess.run([str(args.dumpiigs.resolve()), *mode, str(path)],
                                    capture_output=True, text=True, timeout=30)
            if result.returncode:
                failures.append(f"{mode}: exit {result.returncode}: {result.stderr}")
                continue
            if mode:
                document = json.loads(result.stdout)
                values = {r["sym"]: r["value"] for r in document["records"] if "sym" in r}
                got_origins = [r["origin"] for r in document["records"] if "origin" in r]
                if got_origins != origins:
                    failures.append(f"RELEXPR origins: expected {origins}, got {got_origins}")
            else:
                values = {name: int(value, 16) for name, value in
                          re.findall(r"sym=(\S+).*?val=\$([0-9A-Fa-f]+)", result.stdout)}
            if values != expected:
                failures.append(f"{mode or ['text']}: expected {expected}, got {values}")
        for bad_body in (b"\xee\x02", b"\xee\x02\0\0", b"\xeb\0\x81" + u32(1) + b"\0",
                         b"\xf3\x05\x81" + u32(1) + b"\0"):
            path.write_bytes(segment("INVALID", bad_body, 1))
            for mode in ([], ["--json"], ["--histogram"]):
                result = subprocess.run([str(args.dumpiigs.resolve()), *mode, str(path)],
                                        capture_output=True, text=True, timeout=30)
                if result.returncode == 0:
                    failures.append(f"{mode}: invalid expression framing accepted: {bad_body.hex()}")
    if failures:
        print("FAIL: " + "\n".join(failures))
        return 1
    print("PASS: positional symbols retain logical offsets in text and JSON; legacy fields unchanged")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
