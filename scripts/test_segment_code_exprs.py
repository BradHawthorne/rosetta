#!/usr/bin/env python3
"""Expression records reserve exactly NUMBYTES of segment data.  Ledger TST-22.

Every record of the EXPR family reserves the count of bytes its second byte
gives:

    $EB EXPR / $EC ZEXPR / $ED BEXPR / $F3 LEXPR   op  numbytes  expr
    $EE RELEXPR                                     op  numbytes  origin(4)  expr

`segment_code` (the code oracle behind the corpus round trip, the linked round
trip and four other instruments) read a RELEXPR's count from `i+1+NUMLEN` --
the last byte of the origin, which is 0 for every origin a branch has -- so a
RELEXPR reserved NO bytes and every byte after it in the segment shifted.  No
asmiigs object held a RELEXPR until ASM-65, so the misread stayed invisible
until a correct object made `deasmiigs_corpus_roundtrip` lose 16 modules.
`makebiniigs.py` carried the same line, and zero-filled any expression record
in what it reads as a load file; the System Loader processes no expression
record, so a load file holding one is refused now.

The assertions, for each record type at widths 1..4: `segment_code` returns the
bytes around the record unshifted, with the record's width of zeros between
them; `makebiniigs` refuses the segment rather than flattening it.
"""
from __future__ import annotations

import os
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from corpus_roundtrip import segment_code  # noqa: E402
import makebiniigs  # noqa: E402


def segment(body: bytes) -> bytes:
    """One segment: LOADNAME, Pascal name MAIN, then `body` and END."""
    name = b"MAIN"
    dispname = 44
    dispdata = dispname + 10 + 1 + len(name)
    body = body + b"\x00"
    bytecnt = dispdata + len(body)
    buf = bytearray(bytecnt)
    struct.pack_into("<I", buf, 0, bytecnt)
    buf[14] = 4          # NUMLEN
    buf[15] = 2          # VERSION
    struct.pack_into("<H", buf, 40, dispname)
    struct.pack_into("<H", buf, 42, dispdata)
    buf[dispname:dispname + 10] = b" " * 10
    buf[dispname + 10] = len(name)
    buf[dispname + 11:dispname + 11 + len(name)] = name
    buf[dispdata:] = body
    return bytes(buf)


def record(op: int, width: int) -> bytes:
    expr = bytes([0x83, 3]) + b"ext" + b"\x00"       # PushLabel ext, End
    if op == 0xEE:
        # the origin a branch carries: its field width; its last byte is 0
        return bytes([op, width]) + struct.pack("<I", width) + expr
    return bytes([op, width]) + expr


def main() -> int:
    bad = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail and not ok else ""))
        if not ok:
            bad.append(label)

    before, after = bytes([0x82]), bytes([0xAA, 0xBB])
    with tempfile.TemporaryDirectory(prefix="segexpr_") as td:
        for op, kind in ((0xEB, "EXPR"), (0xEC, "ZEXPR"), (0xED, "BEXPR"),
                         (0xEE, "RELEXPR"), (0xF3, "LEXPR")):
            for width in (1, 2, 3, 4):
                body = (bytes([len(before)]) + before + record(op, width)
                        + bytes([len(after)]) + after)
                blob = segment(body)
                path = os.path.join(td, "%s_%d.omf" % (kind, width))
                with open(path, "wb") as fh:
                    fh.write(blob)
                got = segment_code(path)
                want = [("MAIN", before + bytes(width) + after)]
                check("%s width %d reserves %d byte(s)" % (kind, width, width),
                      got == want, got)
                try:
                    makebiniigs.parse_load_file(Path(path))
                    refused = False
                except makebiniigs.MakeBinError:
                    refused = True
                check("  makebiniigs refuses a load file holding %s" % kind, refused)

    print()
    if bad:
        print("FAIL: segment_code_exprs - %d assertion(s)" % len(bad))
        return 1
    print("PASS: segment_code_exprs")
    return 0


if __name__ == "__main__":
    sys.exit(main())
