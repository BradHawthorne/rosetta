#!/usr/bin/env python3
"""
Self-consistency gate for the DOS 3.2 5-and-3 data path.

The decoder's XOR fix is structural; the corpus has no DOS 3.2 disk to measure
against. This test encodes a 256-byte sector with the inverse of the current
decode_5and3_data layout and checks that a pure-Python reimplementation of that
decoder recovers the bytes and checksum.

When a real DOS 3.2 image is available, point DISKIIGS_5AND3_DISK at it and run
tools that compare extracted sectors -- that is the open measurement, not this
round-trip.
"""
from __future__ import annotations

import struct
import sys

# 5-bit values 0..31 encoded as disk nibbles (standard 5-and-3 table).
# Inverse of a typical denib table; only used for synthetic round-trip.
NIB53 = [
    0xAB, 0xAD, 0xAE, 0xAF, 0xB5, 0xB6, 0xB7, 0xBA,
    0xBB, 0xBD, 0xBE, 0xBF, 0xD6, 0xD7, 0xDA, 0xDB,
    0xDD, 0xDE, 0xDF, 0xEA, 0xEB, 0xED, 0xEE, 0xEF,
    0xF5, 0xF6, 0xF7, 0xFA, 0xFB, 0xFD, 0xFE, 0xFF,
]
DENIB = {n: i for i, n in enumerate(NIB53)}
DENIB[0xAB] = 0  # both 0 and special


def check_c_table() -> bool:
    """Ledger TST-09: assert the C decoder's table is the inverse of NIB53.

    This file used to be a pure-Python encoder/decoder pair -- it never invoked
    diskiigs and never linked `decode_5and3_data`, so it would have passed with
    the C function deleted.  Worse, its hard-coded table (above) is the CORRECT
    canonical one while the C table was the first 32 entries of the 6-AND-2
    table starting at $AB: 13 bytes that are not valid 5-and-3 disk bytes, and
    13 valid ones missing.  `decode_5and3_data` bails when `v == 0 && nib !=
    0xAB`, so any genuine sector containing $EA or $FF was rejected.

    Reading the table out of the C source is not as good as driving the decoder
    -- `decode_5and3_data` is static in main.c and there is no DOS 3.2 image in
    the corpus to drive it with -- but it does cover the actual defect, and it
    fails against the pre-fix table.
    """
    import os
    import re
    here = os.path.dirname(os.path.abspath(__file__))
    src = os.path.join(here, "..", "src", "main.c")
    if not os.path.exists(src):
        print("  SKIP: diskiigs main.c not found")
        return True
    with open(src, encoding="utf-8", errors="replace") as fp:
        text = fp.read()
    m = re.search(r"denib53_table\[256\]\s*=\s*\{(.*?)\};", text, re.S)
    if not m:
        print("  FAIL: denib53_table not found in main.c")
        return False
    got = {}
    for nib, val in re.findall(r"\[0x([0-9A-Fa-f]{2})\]\s*=\s*0x([0-9A-Fa-f]{2})",
                               m.group(1)):
        got[int(nib, 16)] = int(val, 16)
    want = {n: i for i, n in enumerate(NIB53)}
    if got != want:
        missing = sorted(set(want) - set(got))
        extra = sorted(set(got) - set(want))
        print("  FAIL: denib53_table is not the inverse of the canonical table")
        print("        missing: %s" % " ".join("%02X" % n for n in missing))
        print("        extra:   %s" % " ".join("%02X" % n for n in extra))
        return False
    print("  PASS: denib53_table is the inverse of the canonical 5-and-3 table")
    return True



def encode_sector(data: bytes) -> bytes:
    assert len(data) == 256
    # Invert decode_5and3_data low/hi packing from diskiigs main.c
    vals = [0] * 410
    for i in range(256):
        hi = data[i] >> 3
        low = data[i] & 7
        vals[154 + i] = hi
        bit_index = i * 3
        for b in range(3):
            idx = bit_index + b
            group = idx // 5
            shift = 4 - (idx % 5)
            bit = (low >> (2 - b)) & 1
            vals[group] = (vals[group] & ~(1 << shift)) | (bit << shift)

    # Running XOR chain: stored nibble is vals[i] XOR prev_acc
    acc = 0
    nibs = []
    for i in range(410):
        v = vals[i] & 0x1F
        n = v ^ acc
        acc = v
        nibs.append(NIB53[n])
    nibs.append(NIB53[acc & 0x1F])  # checksum nibble
    return bytes(nibs)


def decode_sector(nibs: bytes) -> tuple[bytes, bool]:
    assert len(nibs) >= 411
    acc = 0
    vals = []
    for i in range(410):
        n = nibs[i]
        v = DENIB.get(n)
        if v is None:
            return b"", False
        acc ^= v
        vals.append(acc)
    chk = DENIB.get(nibs[410])
    if chk is None:
        return b"", False
    ok = acc == chk
    out = bytearray(256)
    for i in range(256):
        bit_index = i * 3
        low = 0
        for b in range(3):
            idx = bit_index + b
            group = idx // 5
            shift = 4 - (idx % 5)
            bit = (vals[group] >> shift) & 1
            low = (low << 1) | bit
        hi = vals[154 + i]
        out[i] = ((hi << 3) | (low & 7)) & 0xFF
    return bytes(out), ok


def main() -> int:
    patterns = [
        bytes(range(256)),
        bytes([0x00] * 256),
        bytes([0xFF] * 256),
        bytes([(i * 37 + 11) & 0xFF for i in range(256)]),
    ]
    for p in patterns:
        nibs = encode_sector(p)
        got, ok = decode_sector(nibs)
        if not ok:
            print("FAIL checksum", file=sys.stderr)
            return 1
        if got != p:
            print("FAIL round-trip", file=sys.stderr)
            for i, (a, b) in enumerate(zip(p, got)):
                if a != b:
                    print(f"  first diff at {i}: {a:02X} vs {b:02X}", file=sys.stderr)
                    break
            return 1
    print("PASS 5-and-3 self-consistency (%d patterns)" % len(patterns))
    # Ledger TST-09: the round trip above is self-consistency only -- it never
    # touches the C decoder.  This is the half that does.
    if not check_c_table():
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
