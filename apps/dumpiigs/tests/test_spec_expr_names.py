#!/usr/bin/env python3
"""A spec-framed expression is never read as the house extern form.  DMP-02.

DMP-01 taught dumpiigs asmiigs's legacy house extern reference,

    $EB len op_size  83 <shift> <offset:4> <size> <name_len> <name>

and recognised it by its shape alone, at the top of the generic expression
walk -- which every spec-framed record (`$EB`/`$EE`/`$F3` and GEQU values) also
goes through.  A spec label push `83 05 'abcde' 00` is eight bytes, and so is
the house shape with an empty name: shift 5, offset 'abcd', size 'e', and the
`$00` End read as a zero name length.  Every spec record naming a five-letter
symbol with no addend -- `IMPORT abcde / jsr abcde`, as asmiigs writes it --
printed as

    . ExternRef    (house form)  ref=  shift=5 offset=$64636261 size=101

exit 0.  The house form exists only in the legacy `op_size` framing, so only
that framing may try it.

The assertions, for names of every length 1..12 in each spec record type: the
dump names the label, in text and in JSON, and never reports a house form.
The legacy house record still decodes as one.
"""
from __future__ import annotations

import json
import os
import struct
import subprocess
import sys
import tempfile

DUMP = os.environ.get("DUMPIIGS_BIN")


def omf_with_body(body: bytes) -> bytes:
    """A minimal single-segment OMF v2.1 object whose body is `body`."""
    h = bytearray()
    h += struct.pack("<I", 0)            # BYTECNT, patched below
    h += struct.pack("<I", 0)            # RESSPC
    h += struct.pack("<I", 4)            # LENGTH
    h += bytes([0, 0, 4, 2])             # UNDEFINED LABLEN NUMLEN VERSION
    h += struct.pack("<I", 0)            # BANKSIZE
    h += struct.pack("<H", 0x1000)       # KIND
    h += struct.pack("<H", 0)            # UNDEFINED2
    h += struct.pack("<I", 0)            # ORG
    h += struct.pack("<I", 0)            # ALIGN
    h += bytes([0, 0])                   # NUMSEX LCBANK
    h += struct.pack("<H", 1)            # SEGNUM
    h += struct.pack("<I", 0)            # ENTRY
    h += struct.pack("<H", 0x2C)         # DISPNAME
    h += struct.pack("<H", 0x2C + 20)    # DISPDATA
    h += b"LOADNAME  "
    h += b"\x09SEGNAME  "   # L65-21: LABLEN 0, Pascal SEGNAME
    blob = bytes(h) + body + b"\x00"     # END
    return struct.pack("<I", len(blob)) + blob[4:]


def push(name: bytes) -> bytes:
    return bytes([0x83, len(name)]) + name + b"\x00"


def records(name: bytes):
    """(kind, body) per spec record type naming `name` with no addend."""
    p = push(name)
    yield "EXPR", bytes([0xEB, 2]) + p
    yield "RELEXPR", bytes([0xEE, 2]) + struct.pack("<I", 2) + p
    yield "LEXPR", bytes([0xF3, 2]) + p
    yield "GEQU", (bytes([0xE7, 3]) + b"EQU" + struct.pack("<H", 0)
                   + bytes([ord("N"), 0]) + p)


def json_names(node, out):
    if isinstance(node, dict):
        # a generic push carries "label"; the house form carries "name"
        if node.get("op") == "PushLabel":
            out.append(node.get("label", node.get("name")))
        for v in node.values():
            json_names(v, out)
    elif isinstance(node, list):
        for v in node:
            json_names(v, out)


def main() -> int:
    if not DUMP or not os.path.exists(DUMP):
        print("SKIP: DUMPIIGS_BIN not set or missing")
        return 77
    bad = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail and not ok else ""))
        if not ok:
            bad.append(label)

    def run(path, flags):
        return subprocess.run([DUMP] + flags + [path], capture_output=True,
                              text=True, errors="replace", timeout=120)

    with tempfile.TemporaryDirectory(prefix="specnames_") as td:
        for n in range(1, 13):
            name = b"abcdefghijkl"[:n]
            for kind, body in records(name):
                path = os.path.join(td, "%s_%d.omf" % (kind, n))
                with open(path, "wb") as fh:
                    fh.write(omf_with_body(body))
                t = run(path, [])
                j = run(path, ["--json"])
                names = []
                try:
                    json_names(json.loads(j.stdout), names)
                except ValueError:
                    names = None
                check("%s naming a %d-letter symbol: text names it" % (kind, n),
                      t.returncode == 0 and "label=" + name.decode() in t.stdout
                      and "house form" not in t.stdout, t.stdout.strip()[-160:])
                check("%s naming a %d-letter symbol: JSON names it" % (kind, n),
                      j.returncode == 0 and names == [name.decode()],
                      (j.returncode, names))

        hb = (bytes([0x83, 0x00]) + struct.pack("<I", 0x1F) + bytes([3])
              + bytes([5]) + b"abcde")
        path = os.path.join(td, "house.omf")
        with open(path, "wb") as fh:
            fh.write(omf_with_body(bytes([0xEB, len(hb) + 1, 0x00]) + hb))
        t = run(path, [])
        check("the legacy house record still decodes as the house form",
              t.returncode == 0 and "house form" in t.stdout and "ref=abcde" in t.stdout,
              t.stdout.strip()[-160:])

    print()
    if bad:
        print("FAIL: spec_expr_names - %d assertion(s)" % len(bad))
        return 1
    print("PASS: spec_expr_names")
    return 0


if __name__ == "__main__":
    sys.exit(main())
