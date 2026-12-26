#!/usr/bin/env python3
"""segment_code returns None for short or non-OMF input. Ledger GSOS61-46.

A flattened binary whose first dword is a BYTECNT that still fits the file
used to raise IndexError at the segment-name length byte, because DISPNAME
was used with no range check. The docstring already promised None.
"""
from __future__ import annotations

import os
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from corpus_roundtrip import segment_code  # noqa: E402


def valid_segment() -> bytes:
    """One canonical segment: LOADNAME, Pascal name MAIN, CONST $A9 $01, END."""
    name = b"MAIN"
    dispname = 44
    dispdata = dispname + 10 + 1 + len(name)
    body = bytes([2, 0xA9, 0x01, 0x00])
    bytecnt = dispdata + len(body)
    buf = bytearray(bytecnt)
    struct.pack_into("<I", buf, 0, bytecnt)
    buf[14] = 4
    buf[15] = 2
    struct.pack_into("<H", buf, 40, dispname)
    struct.pack_into("<H", buf, 42, dispdata)
    buf[dispname:dispname + 10] = b" " * 10
    buf[dispname + 10] = len(name)
    buf[dispname + 11:dispname + 11 + len(name)] = name
    buf[dispdata:] = body
    return bytes(buf)


def name_past_end() -> bytes:
    """BYTECNT fits, DISPNAME does not. The measured ATINIT shape, synthetic."""
    buf = bytearray(134)
    struct.pack_into("<I", buf, 0, 96)
    struct.pack_into("<H", buf, 40, 24908)
    struct.pack_into("<H", buf, 42, 25971)
    return bytes(buf)


def opcode_without_length() -> bytes:
    """A segment whose last byte is an $E4 record with no length byte after it."""
    name = b"X"
    dispname = 44
    dispdata = dispname + 10 + 1 + len(name)
    bytecnt = dispdata + 1
    buf = bytearray(bytecnt)
    struct.pack_into("<I", buf, 0, bytecnt)
    buf[14] = 4
    buf[15] = 2
    struct.pack_into("<H", buf, 40, dispname)
    struct.pack_into("<H", buf, 42, dispdata)
    buf[dispname:dispname + 10] = b" " * 10
    buf[dispname + 10] = len(name)
    buf[dispname + 11:dispname + 11 + len(name)] = name
    buf[dispdata] = 0xE4
    return bytes(buf)


def check(label: str, ok: bool, detail: str = "") -> bool:
    print("%s: %s%s" % ("PASS" if ok else "FAIL", label, (" " + detail) if detail else ""))
    return ok


def main() -> int:
    failed = 0
    cases = [
        ("name displacement past the segment", name_past_end()),
        ("record length byte past the segment", opcode_without_length()),
        ("shorter than a segment header", b"\x60\x00\x00\x00"),
    ]
    for label, blob in cases:
        path = None
        try:
            fd, path = tempfile.mkstemp(suffix=".bin")
            os.write(fd, blob)
            os.close(fd)
            fd = None
            try:
                got = segment_code(path)
            except Exception as exc:  # noqa: BLE001 — pre-fix this is IndexError
                failed += not check(label, False, "%s: %s" % (type(exc).__name__, exc))
                continue
            failed += not check(label, got is None, "got %r" % (got,))
        finally:
            if path and os.path.exists(path):
                os.remove(path)

    path = None
    try:
        fd, path = tempfile.mkstemp(suffix=".omf")
        os.write(fd, valid_segment())
        os.close(fd)
        got = segment_code(path)
        failed += not check(
            "a real one-segment object still parses",
            got == [("MAIN", b"\xA9\x01")],
            "got %r" % (got,))
    finally:
        if path and os.path.exists(path):
            os.remove(path)

    missing = os.path.join(tempfile.gettempdir(), "gsos61-46-missing.omf")
    failed += not check("a missing path is None", segment_code(missing) is None)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
