#!/usr/bin/env python3
"""R7 regression fixture generator: a minimal but structurally-valid WOZ2 image
whose TRKS table declares an attacker-controlled bit_count = 0xFFFFFFFF on an
otherwise tiny track.

Layout (WOZ2):
  [0:4]   "WOZ2"
  [4:8]   0xFF 0x0A 0x0D 0x0A
  [8:12]  CRC32 = 0  (spec: 0 means "not computed" -> accepted without check)
  then chunks: INFO (60B), TMAP (160B), TRKS (160*8 table + 1 block of data)

The single mapped track's TRKS entry has block_count=1 (so off+block_count*512
passes the bounds check) but bit_count=0xFFFFFFFF.  BEFORE the R7 fix this drove
max_bytes = bit_count/8 ~= 512 MB malloc and a heap OOB read past the 512-byte
block; AFTER the fix bit_count is clamped to data_bytes*8 so the read stays in
bounds.  The test asserts diskiigs does not crash on this input.
"""
import struct
import sys


def chunk(cid: bytes, body: bytes) -> bytes:
    assert len(cid) == 4
    return cid + struct.pack("<I", len(body)) + body


def main(out_path: str) -> int:
    # INFO chunk: 60 bytes. version(1) disk_type(1) ... ; WOZ2 INFO is 60B.
    info = bytearray(60)
    info[0] = 2        # info version
    info[1] = 1        # disk_type = 5.25"
    # leave the rest zero; the readers only print these fields.

    # TMAP: 160 entries; map track 0 (quarter-track index 0) to track_id 0,
    # everything else 0xFF (unmapped).
    tmap = bytearray(b"\xFF" * 160)
    tmap[0] = 0

    # TRKS: 160-entry table (8 bytes each) + track data blocks.
    # Entry layout: start_block(u16) block_count(u16) bit_count(u32).
    # The WOZ2 spec places track data starting at block 3 of the file, but the
    # diskiigs reader computes data offset as table_bytes + start_block*512
    # RELATIVE TO the TRKS chunk body, so we use start_block=0 and append one
    # 512-byte data block right after the 1280-byte table.
    table = bytearray(160 * 8)
    start_block = 0
    block_count = 1
    bit_count = 0xFFFFFFFF          # <-- the attack value
    struct.pack_into("<HHI", table, 0, start_block, block_count, bit_count)
    track_data = bytes(512)         # one block of (zero) bitstream
    trks_body = bytes(table) + track_data

    body = chunk(b"INFO", bytes(info)) + chunk(b"TMAP", bytes(tmap)) + chunk(b"TRKS", trks_body)

    header = b"WOZ2" + bytes([0xFF, 0x0A, 0x0D, 0x0A]) + struct.pack("<I", 0)  # CRC=0
    out = header + body

    with open(out_path, "wb") as f:
        f.write(out)
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.stderr.write("usage: make_woz2_bitcount_attack.py <out.woz>\n")
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
