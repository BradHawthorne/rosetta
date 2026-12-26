#!/usr/bin/env python3
"""diskiigs CLI regression tests.

APM fixtures use partition-relative logical starts (ledger DSK-08).
Physical corruption and oversized logical lengths remain intentional.

Focuses on behavior that previously produced misleading outcomes:
- Invalid 2IMG header CRC must hard-fail.
- Large raw images without partition maps must not claim definitive block-device status.
"""

import argparse
import json
import os
import random
import struct
import subprocess
import sys
import tempfile


def crc32_rosetta(data: bytes) -> int:
    """CRC32 matching diskiigs/libdisk implementation."""
    crc = 0xFFFFFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 1:
                crc = (crc >> 1) ^ 0xEDB88320
            else:
                crc >>= 1
    return (~crc) & 0xFFFFFFFF


def find_diskiigs(args) -> str:
    base = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    candidates = [
        args.diskiigs if args.diskiigs else None,
        os.path.join(base, "build", "diskiigs", "Release", "diskiigs.exe"),
        os.path.join(base, "build", "diskiigs", "Debug", "diskiigs.exe"),
        os.path.join(base, "build", "diskiigs", "diskiigs.exe"),
        os.path.join(base, "build", "diskiigs", "diskiigs"),
    ]
    tool = next((c for c in candidates if c and os.path.exists(c)), None)
    if not tool:
        print("ERROR: diskiigs executable not found")
        sys.exit(1)
    return tool


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def parse_last_json_object(text: str):
    for line in reversed((text or "").splitlines()):
        line = line.strip()
        if line.startswith("{") and line.endswith("}"):
            try:
                return json.loads(line)
            except json.JSONDecodeError:
                continue
    return None


def write_bad_crc_2mg(path: str) -> None:
    """Write a minimal 2IMG container with intentionally invalid header CRC."""
    # Canonical 2IMG header layout (was the old +2-shifted blocks@16/size@20 that matched
    # diskiigs's malformed reader, not the spec — same class of fix as the WOZ K-9 one below).
    hdr = bytearray(64)
    hdr[0:4] = b"2IMG"
    struct.pack_into("<H", hdr, 8, 64)      # header length (u16)
    struct.pack_into("<H", hdr, 10, 1)      # version (u16)
    struct.pack_into("<I", hdr, 12, 1)      # format=ProDOS
    struct.pack_into("<I", hdr, 16, 0)      # flags
    struct.pack_into("<I", hdr, 20, 1)      # num_blocks
    struct.pack_into("<I", hdr, 24, 64)     # data offset
    struct.pack_into("<I", hdr, 28, 512)    # data length
    struct.pack_into("<I", hdr, 60, 1)      # bogus nonzero CRC
    with open(path, "wb") as f:
        f.write(hdr)
        f.write(bytes(512))


def write_valid_crc_2mg(path: str) -> None:
    """Write a minimal 2IMG container with valid header CRC."""
    payload = bytes(512)
    write_valid_crc_2mg_payload(path, fmt=1, payload=payload)


def write_valid_crc_2mg_payload(path: str, fmt: int, payload: bytes) -> None:
    """Write a 2IMG container with valid header CRC and specified payload."""
    hdr = bytearray(64)
    hdr[0:4] = b"2IMG"
    hdr[4:8] = b"TST0"
    struct.pack_into("<H", hdr, 8, 64)      # header length (u16)
    struct.pack_into("<H", hdr, 10, 1)      # version (u16)
    struct.pack_into("<I", hdr, 12, fmt)    # format
    struct.pack_into("<I", hdr, 16, 0)      # flags
    blocks = (len(payload) + 511) // 512 if fmt != 2 else 0
    struct.pack_into("<I", hdr, 20, blocks)  # num_blocks
    struct.pack_into("<I", hdr, 24, 64)     # data offset
    struct.pack_into("<I", hdr, 28, len(payload))  # data length
    crc_header = bytearray(hdr)
    struct.pack_into("<I", crc_header, 60, 0)
    struct.pack_into("<I", hdr, 60, crc32_rosetta(bytes(crc_header)))
    with open(path, "wb") as f:
        f.write(hdr)
        f.write(payload)


def write_valid_nib_2mg(path: str) -> int:
    """Write a valid 2IMG containing a blank NIB payload. Returns payload size."""
    nib_payload = bytes(0x1A00 * 35)
    write_valid_crc_2mg_payload(path, fmt=2, payload=nib_payload)
    return len(nib_payload)


def write_blank_nib(path: str) -> None:
    """Write a syntactically valid 35-track NIB file (blank data)."""
    track_size = 0x1A00
    with open(path, "wb") as f:
        f.write(bytes(track_size * 35))


def write_minimal_woz1(path: str) -> None:
    """Write a minimal WOZ1 with TMAP+TRKS chunks and no valid sectors."""
    out = bytearray()
    # Header per WOZ spec: "WOZ1" + 0xFF + 0x0A 0x0D 0x0A signature.
    # (Fixed 2026-04 as part of AUDIT K-9 — previous version had bytes 4-7
    # as 0x0A 0x0D 0x0A 0xFF, which matched the header validator's
    # off-by-one bug but not the actual spec.)
    out += b"WOZ1"
    out += bytes([0xFF, 0x0A, 0x0D, 0x0A])
    out += bytes(4)  # CRC placeholder (0 = "not computed", accepted)

    # TMAP chunk: all unmapped tracks
    out += b"TMAP"
    out += struct.pack("<I", 160)
    out += bytes([0xFF] * 160)

    # TRKS chunk: empty track data
    out += b"TRKS"
    out += struct.pack("<I", 0)

    with open(path, "wb") as f:
        f.write(out)


def write_empty_nufx(path: str) -> None:
    """Write a minimal NuFX signature-only file with no records."""
    with open(path, "wb") as f:
        f.write(b"NuFile")


def write_nufx_with_embedded_2img(path: str) -> None:
    """Write a NuFX-like blob with no records but an embedded 2IMG signature."""
    embedded = bytearray(64)
    embedded[0:4] = b"2IMG"
    embedded[4:8] = b"EMB0"
    struct.pack_into("<H", embedded, 8, 64)      # header length (u16)
    struct.pack_into("<H", embedded, 10, 1)      # version (u16)
    struct.pack_into("<I", embedded, 12, 1)      # format=ProDOS
    struct.pack_into("<I", embedded, 16, 0)      # flags
    struct.pack_into("<I", embedded, 20, 1)      # num_blocks
    struct.pack_into("<I", embedded, 24, 64)     # data offset
    struct.pack_into("<I", embedded, 28, 512)    # data length
    crc_header = bytearray(embedded)
    struct.pack_into("<I", crc_header, 60, 0)
    struct.pack_into("<I", embedded, 60, crc32_rosetta(bytes(crc_header)))
    with open(path, "wb") as f:
        f.write(b"NuFile")
        f.write(embedded)
        f.write(bytes(512))


def write_small_raw(path: str, size: int = 512) -> None:
    """Write a tiny invalid disk image payload."""
    with open(path, "wb") as f:
        f.write(bytes(size))


def write_po_with_partition_map(path: str, blocks: int = 1600) -> None:
    """Write a raw block image with a minimal Apple partition map in block 1."""
    if blocks < 2:
        raise ValueError("blocks must be >= 2")
    data = bytearray(blocks * 512)
    blk1 = memoryview(data)[512:1024]
    blk1[0:2] = b"PM"  # 0x504D big-endian
    struct.pack_into(">I", blk1, 4, 1)      # map_entries
    struct.pack_into(">I", blk1, 8, 1)      # pblock_start
    struct.pack_into(">I", blk1, 12, blocks - 1)  # pblock_count
    name = b"Partition Map"
    ptype = b"Apple_partition_map"
    blk1[0x10:0x10 + len(name)] = name
    blk1[0x30:0x30 + len(ptype)] = ptype
    struct.pack_into(">I", blk1, 0x50, 0)   # lblock_start
    struct.pack_into(">I", blk1, 0x54, blocks - 1)  # lblock_count
    with open(path, "wb") as f:
        f.write(data)


def write_po_with_prodos_partition(path: str, blocks: int = 1600,
                                   pstart: int = 10, pcount: int = 16) -> None:
    """Write a raw block image with a map entry and one ProDOS partition entry."""
    if blocks < 4:
        raise ValueError("blocks must be >= 4")
    if pcount <= 0 or pstart <= 2 or pstart + pcount > blocks:
        raise ValueError("invalid partition range")
    data = bytearray(blocks * 512)

    # Entry 1: Apple partition map (block 1).
    blk1 = memoryview(data)[512:1024]
    blk1[0:2] = b"PM"
    struct.pack_into(">I", blk1, 4, 2)      # map_entries
    struct.pack_into(">I", blk1, 8, 1)      # pblock_start
    struct.pack_into(">I", blk1, 12, 2)     # pblock_count
    blk1[0x10:0x10 + len(b"Partition Map")] = b"Partition Map"
    blk1[0x30:0x30 + len(b"Apple_partition_map")] = b"Apple_partition_map"
    struct.pack_into(">I", blk1, 0x50, 0)
    struct.pack_into(">I", blk1, 0x54, 2)

    # Entry 2: Apple_PRODOS payload (block 2).
    blk2 = memoryview(data)[1024:1536]
    blk2[0:2] = b"PM"
    struct.pack_into(">I", blk2, 4, 2)      # map_entries
    struct.pack_into(">I", blk2, 8, pstart)
    struct.pack_into(">I", blk2, 12, pcount)
    blk2[0x10:0x10 + len(b"MAIN")] = b"MAIN"
    blk2[0x30:0x30 + len(b"Apple_PRODOS")] = b"Apple_PRODOS"
    struct.pack_into(">I", blk2, 0x50, 0)
    struct.pack_into(">I", blk2, 0x54, pcount)

    # Fill partition payload blocks with deterministic per-block bytes.
    for i in range(pcount):
        val = (0xA0 + i) & 0xFF
        off = (pstart + i) * 512
        data[off:off + 512] = bytes([val]) * 512

    with open(path, "wb") as f:
        f.write(data)


def write_po_with_invalid_prodos_partition(path: str, blocks: int = 1600) -> None:
    """Write a raw block image where ProDOS partition range exceeds disk size."""
    if blocks < 8:
        raise ValueError("blocks must be >= 8")
    data = bytearray(blocks * 512)

    # Entry 1: Apple partition map (block 1).
    blk1 = memoryview(data)[512:1024]
    blk1[0:2] = b"PM"
    struct.pack_into(">I", blk1, 4, 2)      # map_entries
    struct.pack_into(">I", blk1, 8, 1)
    struct.pack_into(">I", blk1, 12, 2)
    blk1[0x10:0x10 + len(b"Partition Map")] = b"Partition Map"
    blk1[0x30:0x30 + len(b"Apple_partition_map")] = b"Apple_partition_map"
    struct.pack_into(">I", blk1, 0x50, 0)
    struct.pack_into(">I", blk1, 0x54, 2)

    # Entry 2: Invalid Apple_PRODOS payload (out-of-range).
    blk2 = memoryview(data)[1024:1536]
    blk2[0:2] = b"PM"
    struct.pack_into(">I", blk2, 4, 2)
    struct.pack_into(">I", blk2, 8, blocks - 2)   # start near end
    struct.pack_into(">I", blk2, 12, 10)          # count pushes out of range
    blk2[0x10:0x10 + len(b"BAD")] = b"BAD"
    blk2[0x30:0x30 + len(b"Apple_PRODOS")] = b"Apple_PRODOS"
    struct.pack_into(">I", blk2, 0x50, 0)
    struct.pack_into(">I", blk2, 0x54, 10)

    with open(path, "wb") as f:
        f.write(data)


def write_po_with_overflow_map_entries(path: str, blocks: int = 1600) -> None:
    """Write a raw block image with map_entries value exceeding disk bounds."""
    if blocks < 4:
        raise ValueError("blocks must be >= 4")
    data = bytearray(blocks * 512)
    blk1 = memoryview(data)[512:1024]
    blk1[0:2] = b"PM"
    struct.pack_into(">I", blk1, 4, blocks + 100)   # invalid: entries > blocks-1
    struct.pack_into(">I", blk1, 8, 1)
    struct.pack_into(">I", blk1, 12, 2)
    blk1[0x10:0x10 + len(b"Partition Map")] = b"Partition Map"
    blk1[0x30:0x30 + len(b"Apple_partition_map")] = b"Apple_partition_map"
    struct.pack_into(">I", blk1, 0x50, 0)
    struct.pack_into(">I", blk1, 0x54, 2)
    with open(path, "wb") as f:
        f.write(data)


def write_po_with_bad_map_entry_signature(path: str, blocks: int = 1600) -> None:
    """Write a raw block image with a bad signature in a later map entry."""
    if blocks < 20:
        raise ValueError("blocks must be >= 20")
    data = bytearray(blocks * 512)

    # Entry 1: map header
    blk1 = memoryview(data)[512:1024]
    blk1[0:2] = b"PM"
    struct.pack_into(">I", blk1, 4, 3)  # map entry count
    struct.pack_into(">I", blk1, 8, 1)
    struct.pack_into(">I", blk1, 12, 3)
    blk1[0x10:0x10 + len(b"Partition Map")] = b"Partition Map"
    blk1[0x30:0x30 + len(b"Apple_partition_map")] = b"Apple_partition_map"
    struct.pack_into(">I", blk1, 0x50, 0)
    struct.pack_into(">I", blk1, 0x54, 3)

    # Entry 2: valid ProDOS partition.
    blk2 = memoryview(data)[1024:1536]
    blk2[0:2] = b"PM"
    struct.pack_into(">I", blk2, 4, 3)
    struct.pack_into(">I", blk2, 8, 10)
    struct.pack_into(">I", blk2, 12, 4)
    blk2[0x10:0x10 + len(b"GOOD")] = b"GOOD"
    blk2[0x30:0x30 + len(b"Apple_PRODOS")] = b"Apple_PRODOS"
    struct.pack_into(">I", blk2, 0x50, 0)
    struct.pack_into(">I", blk2, 0x54, 4)

    # Entry 3: intentionally invalid signature (not PM).
    blk3 = memoryview(data)[1536:2048]
    blk3[0:2] = b"ZZ"
    struct.pack_into(">I", blk3, 4, 3)
    struct.pack_into(">I", blk3, 8, 20)
    struct.pack_into(">I", blk3, 12, 2)

    # Put deterministic payload bytes for the valid partition.
    for i in range(4):
        val = (0xC0 + i) & 0xFF
        off = (10 + i) * 512
        data[off:off + 512] = bytes([val]) * 512

    with open(path, "wb") as f:
        f.write(data)


def write_po_with_overlapping_partitions(path: str, blocks: int = 1600) -> None:
    """Write a partition map where two partitions overlap in physical range."""
    if blocks < 40:
        raise ValueError("blocks must be >= 40")
    data = bytearray(blocks * 512)

    # Entry 1: map header (3 entries total including map).
    blk1 = memoryview(data)[512:1024]
    blk1[0:2] = b"PM"
    struct.pack_into(">I", blk1, 4, 3)
    struct.pack_into(">I", blk1, 8, 1)
    struct.pack_into(">I", blk1, 12, 3)
    blk1[0x10:0x10 + len(b"Partition Map")] = b"Partition Map"
    blk1[0x30:0x30 + len(b"Apple_partition_map")] = b"Apple_partition_map"
    struct.pack_into(">I", blk1, 0x50, 0)
    struct.pack_into(">I", blk1, 0x54, 3)

    # Entry 2: partition A at 20+8
    blk2 = memoryview(data)[1024:1536]
    blk2[0:2] = b"PM"
    struct.pack_into(">I", blk2, 4, 3)
    struct.pack_into(">I", blk2, 8, 20)
    struct.pack_into(">I", blk2, 12, 8)
    blk2[0x10:0x10 + len(b"A")] = b"A"
    blk2[0x30:0x30 + len(b"Apple_PRODOS")] = b"Apple_PRODOS"
    struct.pack_into(">I", blk2, 0x50, 0)
    struct.pack_into(">I", blk2, 0x54, 8)

    # Entry 3: partition B overlaps at 24+8
    blk3 = memoryview(data)[1536:2048]
    blk3[0:2] = b"PM"
    struct.pack_into(">I", blk3, 4, 3)
    struct.pack_into(">I", blk3, 8, 24)
    struct.pack_into(">I", blk3, 12, 8)
    blk3[0x10:0x10 + len(b"B")] = b"B"
    blk3[0x30:0x30 + len(b"Apple_PRODOS")] = b"Apple_PRODOS"
    struct.pack_into(">I", blk3, 0x50, 0)
    struct.pack_into(">I", blk3, 0x54, 8)

    with open(path, "wb") as f:
        f.write(data)


def write_po_with_inconsistent_logical_span(path: str, blocks: int = 1600) -> None:
    """Write a partition map entry where logical span exceeds physical span."""
    if blocks < 40:
        raise ValueError("blocks must be >= 40")
    data = bytearray(blocks * 512)

    blk1 = memoryview(data)[512:1024]
    blk1[0:2] = b"PM"
    struct.pack_into(">I", blk1, 4, 2)
    struct.pack_into(">I", blk1, 8, 1)
    struct.pack_into(">I", blk1, 12, 2)
    blk1[0x10:0x10 + len(b"Partition Map")] = b"Partition Map"
    blk1[0x30:0x30 + len(b"Apple_partition_map")] = b"Apple_partition_map"
    struct.pack_into(">I", blk1, 0x50, 0)
    struct.pack_into(">I", blk1, 0x54, 2)

    blk2 = memoryview(data)[1024:1536]
    blk2[0:2] = b"PM"
    struct.pack_into(">I", blk2, 4, 2)
    struct.pack_into(">I", blk2, 8, 20)
    struct.pack_into(">I", blk2, 12, 8)   # physical
    blk2[0x10:0x10 + len(b"BADLOG")] = b"BADLOG"
    blk2[0x30:0x30 + len(b"Apple_PRODOS")] = b"Apple_PRODOS"
    struct.pack_into(">I", blk2, 0x50, 0)
    struct.pack_into(">I", blk2, 0x54, 12)  # logical > physical => inconsistent

    with open(path, "wb") as f:
        f.write(data)


def write_smartport_manifest(path: str, entries) -> None:
    """Write a SmartPort build manifest JSON file."""
    with open(path, "w", encoding="utf-8") as f:
        json.dump({"partitions": entries}, f, indent=2)


def write_prodos_partition_payload(path: str, blocks: int = 8, base: int = 0x50) -> None:
    """Write a stand-alone partition payload with a minimal ProDOS volume header.

    Ledger DSK-04.  This fixture used to write entry_length at +37,
    entries_per_block at +38 and bit_map_pointer at +41 -- the offsets diskiigs's
    own malformed validator read, and two bytes too high.  It therefore built a
    volume that only the BUGGY validator accepted, which is why correcting the
    validator made this test fail: the synthetic payload was never a real ProDOS
    volume.  A third copy of the wrong layout, in a fixture, is how a
    self-consistent defect stays green.  These are now the real offsets.
    """
    if blocks < 6:
        raise ValueError("blocks must be >= 6")
    data = bytearray(blocks * 512)
    hdr = memoryview(data)[2 * 512:3 * 512]
    hdr[4] = (0x0F << 4) | 4  # storage type + name length
    hdr[5:9] = b"TEST"
    hdr[35] = 0x27            # entry_length   (was +37)
    hdr[36] = 13              # entries_per_blk (was +38)
    struct.pack_into("<H", hdr, 39, 5)  # bit_map_pointer (was +41)
    for i in range(blocks):
        val = (base + i) & 0xFF
        off = i * 512
        data[off:off + 512] = bytes([val]) * 512
    # Keep header fields after filling pattern bytes.
    hdr = memoryview(data)[2 * 512:3 * 512]
    hdr[4] = (0x0F << 4) | 4
    hdr[5:9] = b"TEST"
    hdr[35] = 0x27
    hdr[36] = 13
    struct.pack_into("<H", hdr, 39, 5)
    with open(path, "wb") as f:
        f.write(data)


def test_invalid_2mg_crc_rejected(diskiigs: str, tmpdir: str) -> bool:
    """Ledger DSK-07 changed this contract deliberately.

    Bytes $3C..$3F are RESERVED by the published 2IMG specification and required
    to be zero.  Rosetta writes its own CRC32 there -- a non-standard extension
    -- and used to HARD-REJECT any image whose reserved bytes were non-zero and
    did not match that algorithm.  An image written by another tool that used
    the reserved space was refused outright: an interoperability failure caused
    by our own extension rather than by the image.

    The original intent -- a mismatch must not pass unnoticed -- is preserved:
    the load now WARNS and succeeds.
    """
    print("Test 1: a 2IMG with foreign reserved bytes loads, with a warning...")
    path = os.path.join(tmpdir, "bad_crc.2mg")
    write_bad_crc_2mg(path)
    r = run([diskiigs, "info", path])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: refused an image the 2IMG spec permits (rc=%d)" % r.returncode)
        return False
    if "reserved bytes" not in merged:
        print("  FAIL: loaded silently -- expected a reserved-bytes warning")
        return False
    print("  PASS")
    return True


def test_valid_2mg_crc_accepts(diskiigs: str, tmpdir: str) -> bool:
    print("Test 2: valid 2IMG CRC is accepted...")
    path = os.path.join(tmpdir, "good_crc.2mg")
    write_valid_crc_2mg(path)
    r = run([diskiigs, "info", path])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: command failed for valid CRC")
        return False
    if "Invalid 2IMG header/CRC" in merged:
        print("  FAIL: valid CRC incorrectly rejected")
        return False
    if "2IMG Header CRC32:" not in merged:
        print("  FAIL: expected CRC reporting missing")
        return False
    print("  PASS")
    return True


def test_large_raw_image_block_device_message(diskiigs: str, tmpdir: str) -> bool:
    print("Test 3: large raw image does not claim definitive block device...")
    path = os.path.join(tmpdir, "raw_800k.po")
    with open(path, "wb") as f:
        f.write(bytes(800 * 1024))
    r = run([diskiigs, "info", path])
    out = r.stdout or ""
    if r.returncode != 0:
        print("  FAIL: info failed on valid raw image")
        return False
    if "Partition map: none" not in out:
        print("  FAIL: expected partition-map summary missing")
        return False
    if "Block device: possible (size > 140K, no Apple partition map detected)" not in out:
        print("  FAIL: expected cautious block-device message missing")
        return False
    if "Block device: yes (SmartPort/HDV)" in out:
        print("  FAIL: old misleading block-device message still present")
        return False
    print("  PASS")
    return True


def test_nib_convert_warning_parity(diskiigs: str, tmpdir: str) -> bool:
    print("Test 4: nib-convert emits one mismatch warning...")
    src = os.path.join(tmpdir, "blank.nib")
    dst = os.path.join(tmpdir, "nib_out.dsk")
    write_blank_nib(src)
    r = run([diskiigs, "nib-convert", src, dst, "--order", "prodos"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: nib-convert failed on valid blank NIB fixture")
        return False
    needle = "Warning: output order=prodos but extension suggests dos"
    count = merged.count(needle)
    if count != 1:
        print(f"  FAIL: expected exactly one mismatch warning, got {count}")
        return False
    print("  PASS")
    return True


def test_woz_convert_warning_parity(diskiigs: str, tmpdir: str) -> bool:
    print("Test 5: woz-convert emits one mismatch warning...")
    src = os.path.join(tmpdir, "blank.woz")
    dst = os.path.join(tmpdir, "woz_out.dsk")
    write_minimal_woz1(src)
    r = run([diskiigs, "woz-convert", src, dst, "--order", "prodos"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: woz-convert failed on valid minimal WOZ fixture")
        return False
    needle = "Warning: output order=prodos but extension suggests dos"
    count = merged.count(needle)
    if count != 1:
        print(f"  FAIL: expected exactly one mismatch warning, got {count}")
        return False
    print("  PASS")
    return True


def test_nib_convert_no_mismatch_warning_when_matching(diskiigs: str, tmpdir: str) -> bool:
    print("Test 6: nib-convert emits no mismatch warning when extension matches...")
    src = os.path.join(tmpdir, "blank_match.nib")
    dst = os.path.join(tmpdir, "nib_out_match.po")
    write_blank_nib(src)
    r = run([diskiigs, "nib-convert", src, dst, "--order", "prodos"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: nib-convert failed on valid blank NIB fixture")
        return False
    needle = "Warning: output order=prodos but extension suggests dos"
    if needle in merged:
        print("  FAIL: unexpected mismatch warning for matching extension/order")
        return False
    print("  PASS")
    return True


def test_woz_convert_no_mismatch_warning_when_matching(diskiigs: str, tmpdir: str) -> bool:
    print("Test 7: woz-convert emits no mismatch warning when extension matches...")
    src = os.path.join(tmpdir, "blank_match.woz")
    dst = os.path.join(tmpdir, "woz_out_match.po")
    write_minimal_woz1(src)
    r = run([diskiigs, "woz-convert", src, dst, "--order", "prodos"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: woz-convert failed on valid minimal WOZ fixture")
        return False
    needle = "Warning: output order=prodos but extension suggests dos"
    if needle in merged:
        print("  FAIL: unexpected mismatch warning for matching extension/order")
        return False
    print("  PASS")
    return True


def test_shk_extract_empty_archive_fails(diskiigs: str, tmpdir: str) -> bool:
    print("Test 8: shk-extract fails when no payloads are extracted...")
    src = os.path.join(tmpdir, "empty.shk")
    out_dir = os.path.join(tmpdir, "empty_out")
    os.makedirs(out_dir, exist_ok=True)
    write_empty_nufx(src)
    r = run([diskiigs, "shk-extract", src, out_dir])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: shk-extract succeeded despite no extracted payloads")
        return False
    if "No payloads extracted" not in merged:
        print("  FAIL: expected no-payload error message missing")
        return False
    print("  PASS")
    return True


def test_shk_list_empty_archive_fails(diskiigs: str, tmpdir: str) -> bool:
    print("Test 9: shk-list fails when no records exist...")
    src = os.path.join(tmpdir, "empty_list.shk")
    write_empty_nufx(src)
    r = run([diskiigs, "shk-list", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: shk-list succeeded despite zero records")
        return False
    if "No NuFX records found" not in merged:
        print("  FAIL: expected no-records message missing")
        return False
    print("  PASS")
    return True


def test_dos33_info_invalid_image_fails(diskiigs: str, tmpdir: str) -> bool:
    print("Test 10: dos33-info fails on invalid image...")
    src = os.path.join(tmpdir, "bad_dos33.dsk")
    write_small_raw(src)
    r = run([diskiigs, "dos33-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: dos33-info succeeded on invalid image")
        return False
    if "Not a DOS 3.3 140K image" not in merged:
        print("  FAIL: expected DOS 3.3 invalid-image message missing")
        return False
    print("  PASS")
    return True


def test_dos32_info_invalid_image_fails(diskiigs: str, tmpdir: str) -> bool:
    print("Test 11: dos32-info fails on invalid image...")
    src = os.path.join(tmpdir, "bad_dos32.dsk")
    write_small_raw(src)
    r = run([diskiigs, "dos32-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: dos32-info succeeded on invalid image")
        return False
    if "Not a DOS 3.2 13-sector image" not in merged:
        print("  FAIL: expected DOS 3.2 invalid-image message missing")
        return False
    print("  PASS")
    return True


def test_shk_extract_requires_explicit_scan(diskiigs: str, tmpdir: str) -> bool:
    print("Test 12: shk-extract requires explicit scan fallback...")
    src = os.path.join(tmpdir, "embedded_default_fail.shk")
    out_dir = os.path.join(tmpdir, "embedded_default_out")
    os.makedirs(out_dir, exist_ok=True)
    write_nufx_with_embedded_2img(src)

    r = run([diskiigs, "shk-extract", src, out_dir])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: default shk-extract succeeded via implicit scan fallback")
        return False
    if "No payloads extracted" not in merged:
        print("  FAIL: expected no-payload message missing")
        return False
    print("  PASS")
    return True


def test_shk_extract_scan_option_salvages_embedded(diskiigs: str, tmpdir: str) -> bool:
    print("Test 13: shk-extract --scan salvages embedded images...")
    src = os.path.join(tmpdir, "embedded_scan_ok.shk")
    out_dir = os.path.join(tmpdir, "embedded_scan_out")
    os.makedirs(out_dir, exist_ok=True)
    write_nufx_with_embedded_2img(src)

    r = run([diskiigs, "shk-extract", src, out_dir, "--scan"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: shk-extract --scan failed to salvage embedded payload")
        return False
    if "Extracted 2IMG:" not in merged:
        print("  FAIL: expected embedded 2IMG extraction message missing")
        return False
    print("  PASS")
    return True


def test_img2_info_reports_format(diskiigs: str, tmpdir: str) -> bool:
    print("Test 14: img2-info reports header and payload format...")
    src = os.path.join(tmpdir, "img2_info.2mg")
    write_valid_crc_2mg(src)
    r = run([diskiigs, "img2-info", src])
    out = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: img2-info failed on valid 2IMG")
        return False
    if "2IMG: yes" not in out or "Payload format:" not in out:
        print("  FAIL: img2-info output missing expected fields")
        return False
    print("  PASS")
    return True


def test_img2_convert_nib_payload_to_nib(diskiigs: str, tmpdir: str) -> bool:
    print("Test 15: img2-convert exports NIB payload...")
    src = os.path.join(tmpdir, "img2_nib.2mg")
    expected_size = write_valid_nib_2mg(src)
    dst = os.path.join(tmpdir, "img2_nib_out.nib")
    r = run([diskiigs, "img2-convert", src, dst])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: img2-convert failed for NIB payload")
        return False
    if "Wrote NIB payload:" not in merged:
        print("  FAIL: expected NIB payload write message missing")
        return False
    if not os.path.exists(dst):
        print("  FAIL: NIB output file missing")
        return False
    if os.path.getsize(dst) != expected_size:
        print("  FAIL: NIB output size mismatch")
        return False
    print("  PASS")
    return True


def test_img2_convert_rejects_non_img2(diskiigs: str, tmpdir: str) -> bool:
    print("Test 16: img2-convert rejects non-2IMG input...")
    src = os.path.join(tmpdir, "not_img2.bin")
    dst = os.path.join(tmpdir, "not_img2_out.po")
    write_small_raw(src, 1024)
    r = run([diskiigs, "img2-convert", src, dst])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: img2-convert succeeded on non-2IMG input")
        return False
    if "Not a 2IMG/2MG file" not in merged:
        print("  FAIL: expected non-2IMG rejection message missing")
        return False
    print("  PASS")
    return True


def test_img2_repack_roundtrip(diskiigs: str, tmpdir: str) -> bool:
    print("Test 17: img2-repack creates a valid 2IMG output...")
    src = os.path.join(tmpdir, "img2_repack_src.2mg")
    dst = os.path.join(tmpdir, "img2_repack_out.2mg")
    write_valid_crc_2mg(src)
    r = run([diskiigs, "img2-repack", src, dst])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: img2-repack failed for valid 2IMG input")
        return False
    if "Repacked 2IMG:" not in merged:
        print("  FAIL: img2-repack summary missing")
        return False
    if not os.path.exists(dst):
        print("  FAIL: img2-repack did not create output")
        return False
    ri = run([diskiigs, "img2-info", dst])
    if ri.returncode != 0:
        print("  FAIL: img2-info failed on repacked output")
        return False
    print("  PASS")
    return True


def test_rwts_scan_json_reports_methods(diskiigs: str, tmpdir: str) -> bool:
    print("Test 18: rwts-scan --json reports method profile...")
    src = os.path.join(tmpdir, "rwts_scan_dos33.dsk")
    with open(src, "wb") as f:
        f.write(bytes(143360))
    r = run([diskiigs, "rwts-scan", src, "--json", "--best-effort"])
    out = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: rwts-scan --json failed")
        return False
    if "\"methods\"" not in out or "\"confidence\"" not in out:
        print("  FAIL: rwts-scan JSON output missing expected fields")
        return False
    print("  PASS")
    return True


def test_rwts_scan_requires_best_effort_when_unknown(diskiigs: str, tmpdir: str) -> bool:
    print("Test 19: rwts-scan rejects unknown profile without --best-effort...")
    src = os.path.join(tmpdir, "rwts_scan_unknown.bin")
    write_small_raw(src, 1024)
    r = run([diskiigs, "rwts-scan", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: rwts-scan unexpectedly succeeded on unknown profile")
        return False
    if "No recognizable RWTS profile" not in merged:
        print("  FAIL: expected rwts-scan strict rejection message missing")
        return False
    print("  PASS")
    return True


def test_rwts_extract_best_effort_writes_fallback(diskiigs: str, tmpdir: str) -> bool:
    print("Test 20: rwts-extract --best-effort writes raw payload fallback...")
    src = os.path.join(tmpdir, "rwts_extract_unknown.bin")
    out_dir = os.path.join(tmpdir, "rwts_extract_unknown_out")
    write_small_raw(src, 3072)
    r = run([diskiigs, "rwts-extract", src, out_dir, "--best-effort"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: rwts-extract --best-effort failed")
        return False
    if "RWTS fallback extracted raw payload:" not in merged:
        print("  FAIL: rwts-extract fallback summary missing")
        return False
    fallback = os.path.join(out_dir, "rwts_raw_payload.bin")
    if not os.path.exists(fallback):
        print("  FAIL: rwts-extract fallback artifact missing")
        return False
    print("  PASS")
    return True


def test_softswitch_scan_detects_events(diskiigs: str, tmpdir: str) -> bool:
    print("Test 21: softswitch-scan detects Disk II softswitch access...")
    src = os.path.join(tmpdir, "softswitch.bin")
    # LDA $C0E9 ; STA $C0EA ; JMP $C0EB
    payload = bytes([0xAD, 0xE9, 0xC0, 0x8D, 0xEA, 0xC0, 0x4C, 0xEB, 0xC0])
    with open(src, "wb") as f:
        f.write(payload)
    r = run([diskiigs, "softswitch-scan", src, "--json"])
    out = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: softswitch-scan failed on valid fixture")
        return False
    if "\"events\"" not in out:
        print("  FAIL: softswitch-scan JSON missing events count")
        return False
    if "C0EA" not in out:
        print("  FAIL: softswitch-scan did not report expected register activity")
        return False
    if "\"drive_select_activity\"" not in out:
        print("  FAIL: softswitch-scan JSON missing flags")
        return False
    if "\"registers\"" not in out:
        print("  FAIL: softswitch-scan JSON missing register list")
        return False
    print("  PASS")
    return True


def test_protect_scan_nib_reports_findings(diskiigs: str, tmpdir: str) -> bool:
    print("Test 22: protect-scan on NIB emits findings profile...")
    src = os.path.join(tmpdir, "protect_scan.nib")
    write_blank_nib(src)
    r = run([diskiigs, "protect-scan", src, "--json"])
    out = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: protect-scan failed on NIB fixture")
        return False
    if "\"findings\"" not in out or "\"anomaly_tracks\"" not in out:
        print("  FAIL: protect-scan JSON missing findings")
        return False
    print("  PASS")
    return True


def test_preserve_copy_woz_roundtrip(diskiigs: str, tmpdir: str) -> bool:
    print("Test 23: preserve-copy preserves WOZ byte-for-byte...")
    src = os.path.join(tmpdir, "preserve_src.woz")
    dst = os.path.join(tmpdir, "preserve_out.woz")
    write_minimal_woz1(src)
    r = run([diskiigs, "preserve-copy", src, dst])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: preserve-copy failed on WOZ input")
        return False
    if "Preserved WOZ copy:" not in merged:
        print("  FAIL: preserve-copy summary missing")
        return False
    if not os.path.exists(dst):
        print("  FAIL: preserve-copy did not create output")
        return False
    with open(src, "rb") as f:
        a = f.read()
    with open(dst, "rb") as f:
        b = f.read()
    if a != b:
        print("  FAIL: preserve-copy output differs from input")
        return False
    print("  PASS")
    return True


def test_smartport_info_requires_partition_map(diskiigs: str, tmpdir: str) -> bool:
    print("Test 24: smartport-info fails when partition map is absent...")
    src = os.path.join(tmpdir, "smartport_no_map.po")
    with open(src, "wb") as f:
        f.write(bytes(800 * 1024))
    r = run([diskiigs, "smartport-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-info succeeded without partition map")
        return False
    if "Partition map: none" not in merged or "No Apple partition map detected" not in merged:
        print("  FAIL: expected missing-partition-map diagnostics not found")
        return False
    print("  PASS")
    return True


def test_smartport_info_reports_partition_map(diskiigs: str, tmpdir: str) -> bool:
    print("Test 25: smartport-info reports partition map details...")
    src = os.path.join(tmpdir, "smartport_map.po")
    write_po_with_partition_map(src, 1600)
    r = run([diskiigs, "smartport-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: smartport-info failed on valid partition-map image")
        return False
    if "Partition map: entries=1" not in merged or "SmartPort: yes (partition map present)" not in merged:
        print("  FAIL: expected smartport partition-map output missing")
        return False
    print("  PASS")
    return True


def test_smartport_extract_requires_partition_map(diskiigs: str, tmpdir: str) -> bool:
    print("Test 26: smartport-extract fails when partition map is absent...")
    src = os.path.join(tmpdir, "smartport_extract_no_map.po")
    out_dir = os.path.join(tmpdir, "smartport_extract_no_map_out")
    with open(src, "wb") as f:
        f.write(bytes(800 * 1024))
    r = run([diskiigs, "smartport-extract", src, out_dir])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-extract succeeded without partition map")
        return False
    if "No Apple partition map detected" not in merged:
        print("  FAIL: expected missing-partition-map error not found")
        return False
    if os.path.isdir(out_dir) and any(os.scandir(out_dir)):
        print("  FAIL: smartport-extract wrote artifacts despite failing")
        return False
    print("  PASS")
    return True


def test_smartport_extract_writes_prodos_partition(diskiigs: str, tmpdir: str) -> bool:
    print("Test 27: smartport-extract writes ProDOS partition payload...")
    src = os.path.join(tmpdir, "smartport_extract_map.po")
    out_dir = os.path.join(tmpdir, "smartport_extract_map_out")
    write_po_with_prodos_partition(src, 1600, 10, 16)
    r = run([diskiigs, "smartport-extract", src, out_dir])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: smartport-extract failed on valid mapped image")
        return False
    if "Partition extract summary: extracted=1" not in merged:
        print("  FAIL: expected extract summary missing")
        return False
    if not os.path.isdir(out_dir):
        print("  FAIL: output directory missing")
        return False
    files = [name for name in os.listdir(out_dir) if name.endswith(".po")]
    if len(files) != 1:
        print("  FAIL: expected exactly one extracted partition image")
        return False
    out_path = os.path.join(out_dir, files[0])
    with open(out_path, "rb") as f:
        data = f.read()
    if len(data) != 16 * 512:
        print("  FAIL: extracted partition has wrong size")
        return False
    if data[:512] != bytes([0xA0]) * 512 or data[-512:] != bytes([0xAF]) * 512:
        print("  FAIL: extracted partition payload bytes do not match source blocks")
        return False
    print("  PASS")
    return True


def test_smartport_build_rejects_unaligned_partition(diskiigs: str, tmpdir: str) -> bool:
    print("Test 28: smartport-build rejects unaligned partition payload...")
    part = os.path.join(tmpdir, "bad_partition.bin")
    out = os.path.join(tmpdir, "smartport_bad_out.po")
    with open(part, "wb") as f:
        f.write(bytes(1000))
    r = run([diskiigs, "smartport-build", out, part])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-build accepted non-512-aligned payload")
        return False
    if "non-empty multiple of 512 bytes" not in merged:
        print("  FAIL: expected unaligned payload error missing")
        return False
    if os.path.exists(out):
        print("  FAIL: smartport-build left output file after failure")
        return False
    print("  PASS")
    return True


def test_smartport_build_roundtrip_partition(diskiigs: str, tmpdir: str) -> bool:
    print("Test 29: smartport-build roundtrips partition payload via smartport-extract...")
    part = os.path.join(tmpdir, "part_payload.po")
    out = os.path.join(tmpdir, "smartport_built.po")
    extract_dir = os.path.join(tmpdir, "smartport_built_extract")
    write_prodos_partition_payload(part, 8)

    rb = run([diskiigs, "smartport-build", out, part])
    merged_build = (rb.stdout or "") + "\n" + (rb.stderr or "")
    if rb.returncode != 0:
        print("  FAIL: smartport-build failed for valid partition payload")
        return False
    if "SmartPort build: wrote" not in merged_build:
        print("  FAIL: expected smartport-build summary missing")
        return False
    if not os.path.exists(out):
        print("  FAIL: smartport-build did not create output image")
        return False

    ri = run([diskiigs, "smartport-info", out])
    merged_info = (ri.stdout or "") + "\n" + (ri.stderr or "")
    if ri.returncode != 0:
        print("  FAIL: smartport-info failed on built image")
        return False
    if "Partition map: entries=2" not in merged_info or "SmartPort: yes (partition map present)" not in merged_info:
        print("  FAIL: smartport-info missing partition-map evidence on built image")
        return False

    re = run([diskiigs, "smartport-extract", out, extract_dir])
    merged_extract = (re.stdout or "") + "\n" + (re.stderr or "")
    if re.returncode != 0:
        print("  FAIL: smartport-extract failed on built image")
        return False
    if "Partition extract summary: extracted=1" not in merged_extract:
        print("  FAIL: smartport-extract summary missing on built image")
        return False
    files = [name for name in os.listdir(extract_dir) if name.endswith(".po")]
    if len(files) != 1:
        print("  FAIL: expected exactly one extracted partition from built image")
        return False
    extracted_path = os.path.join(extract_dir, files[0])
    with open(part, "rb") as f:
        expected = f.read()
    with open(extracted_path, "rb") as f:
        actual = f.read()
    if actual != expected:
        print("  FAIL: extracted partition payload does not match source payload")
        return False
    print("  PASS")
    return True


def test_smartport_build_2mg_roundtrip_partition(diskiigs: str, tmpdir: str) -> bool:
    print("Test 30: smartport-build .2mg roundtrips partition payload...")
    part = os.path.join(tmpdir, "part_payload_2mg.po")
    out = os.path.join(tmpdir, "smartport_built.2mg")
    extract_dir = os.path.join(tmpdir, "smartport_built_2mg_extract")
    write_prodos_partition_payload(part, 8, 0x20)

    rb = run([diskiigs, "smartport-build", out, part])
    merged_build = (rb.stdout or "") + "\n" + (rb.stderr or "")
    if rb.returncode != 0:
        print("  FAIL: smartport-build failed for valid .2mg output")
        return False
    if "SmartPort build: wrote" not in merged_build:
        print("  FAIL: smartport-build summary missing for .2mg")
        return False

    ri2 = run([diskiigs, "img2-info", out])
    merged_i2 = (ri2.stdout or "") + "\n" + (ri2.stderr or "")
    if ri2.returncode != 0:
        print("  FAIL: img2-info failed on smartport-build .2mg output")
        return False
    if "2IMG: yes" not in merged_i2 or "2IMG Format: 1" not in merged_i2 or "Payload format:" not in merged_i2:
        print("  FAIL: img2-info missing expected 2IMG metadata")
        return False

    ri = run([diskiigs, "smartport-info", out])
    merged_info = (ri.stdout or "") + "\n" + (ri.stderr or "")
    if ri.returncode != 0:
        print("  FAIL: smartport-info failed on built .2mg image")
        return False
    if "Partition map: entries=2" not in merged_info or "SmartPort: yes (partition map present)" not in merged_info:
        print("  FAIL: smartport-info missing partition-map evidence on built .2mg image")
        return False

    re = run([diskiigs, "smartport-extract", out, extract_dir])
    merged_extract = (re.stdout or "") + "\n" + (re.stderr or "")
    if re.returncode != 0:
        print("  FAIL: smartport-extract failed on built .2mg image")
        return False
    if "Partition extract summary: extracted=1" not in merged_extract:
        print("  FAIL: smartport-extract summary missing on built .2mg image")
        return False
    files = [name for name in os.listdir(extract_dir) if name.endswith(".po")]
    if len(files) != 1:
        print("  FAIL: expected one extracted partition from built .2mg image")
        return False
    extracted_path = os.path.join(extract_dir, files[0])
    with open(part, "rb") as f:
        expected = f.read()
    with open(extracted_path, "rb") as f:
        actual = f.read()
    if actual != expected:
        print("  FAIL: extracted .2mg partition payload does not match source payload")
        return False
    print("  PASS")
    return True


def test_smartport_build_multi_partition_roundtrip(diskiigs: str, tmpdir: str) -> bool:
    print("Test 31: smartport-build roundtrips multiple partitions...")
    part1 = os.path.join(tmpdir, "part_multi_1.po")
    part2 = os.path.join(tmpdir, "part_multi_2.po")
    out = os.path.join(tmpdir, "smartport_multi.po")
    extract_dir = os.path.join(tmpdir, "smartport_multi_extract")
    write_prodos_partition_payload(part1, 8, 0x30)
    write_prodos_partition_payload(part2, 12, 0x90)

    rb = run([diskiigs, "smartport-build", out, part1, part2])
    merged_build = (rb.stdout or "") + "\n" + (rb.stderr or "")
    if rb.returncode != 0:
        print("  FAIL: smartport-build failed for multi-partition build")
        return False
    if "entries=3" not in merged_build:
        print("  FAIL: smartport-build did not report expected map entry count")
        return False

    ri = run([diskiigs, "smartport-info", out])
    merged_info = (ri.stdout or "") + "\n" + (ri.stderr or "")
    if ri.returncode != 0:
        print("  FAIL: smartport-info failed on multi-partition image")
        return False
    if "Partition map: entries=3" not in merged_info:
        print("  FAIL: smartport-info missing expected entry count for multi-partition image")
        return False

    re = run([diskiigs, "smartport-extract", out, extract_dir])
    merged_extract = (re.stdout or "") + "\n" + (re.stderr or "")
    if re.returncode != 0:
        print("  FAIL: smartport-extract failed on multi-partition image")
        return False
    if "Partition extract summary: extracted=2" not in merged_extract:
        print("  FAIL: smartport-extract summary missing expected extracted count")
        return False

    files = [name for name in os.listdir(extract_dir) if name.endswith(".po")]
    if len(files) != 2:
        print("  FAIL: expected two extracted partitions from multi-partition image")
        return False

    expected_payloads = []
    with open(part1, "rb") as f:
        expected_payloads.append(f.read())
    with open(part2, "rb") as f:
        expected_payloads.append(f.read())
    expected_payloads.sort()

    actual_payloads = []
    for name in files:
        with open(os.path.join(extract_dir, name), "rb") as f:
            actual_payloads.append(f.read())
    actual_payloads.sort()

    if actual_payloads != expected_payloads:
        print("  FAIL: extracted multi-partition payloads do not match source payloads")
        return False
    print("  PASS")
    return True


def test_smartport_extract_all_includes_partition_map(diskiigs: str, tmpdir: str) -> bool:
    print("Test 32: smartport-extract --all includes partition-map entry...")
    src = os.path.join(tmpdir, "smartport_all_map.po")
    out_dir = os.path.join(tmpdir, "smartport_all_map_out")
    write_po_with_prodos_partition(src, 1600, 10, 16)
    r = run([diskiigs, "smartport-extract", src, out_dir, "--all"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: smartport-extract --all failed on valid mapped image")
        return False
    if "Partition extract summary: extracted=2" not in merged:
        print("  FAIL: expected extracted=2 summary missing for --all")
        return False
    files = [name for name in os.listdir(out_dir) if name.endswith(".po")]
    if len(files) != 2:
        print("  FAIL: expected map+partition outputs for --all")
        return False
    sizes = sorted(os.path.getsize(os.path.join(out_dir, n)) for n in files)
    if sizes != [2 * 512, 16 * 512]:
        print("  FAIL: --all output sizes do not match expected map+payload sizes")
        return False
    print("  PASS")
    return True


def test_smartport_extract_fails_on_invalid_partition_range(diskiigs: str, tmpdir: str) -> bool:
    print("Test 33: smartport-extract fails on invalid partition block range...")
    src = os.path.join(tmpdir, "smartport_bad_range.po")
    out_dir = os.path.join(tmpdir, "smartport_bad_range_out")
    write_po_with_invalid_prodos_partition(src, 1600)
    r = run([diskiigs, "smartport-extract", src, out_dir])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-extract succeeded despite invalid partition range")
        return False
    if "Invalid partition" not in merged or "exceeds disk size" not in merged:
        print("  FAIL: expected invalid-range diagnostics missing")
        return False
    if os.path.isdir(out_dir) and any(os.scandir(out_dir)):
        print("  FAIL: smartport-extract wrote artifacts on invalid-range failure")
        return False
    print("  PASS")
    return True


def test_smartport_info_fails_on_overflow_map_entries(diskiigs: str, tmpdir: str) -> bool:
    print("Test 34: smartport-info fails on overflow partition-map entry count...")
    src = os.path.join(tmpdir, "smartport_overflow_entries.po")
    write_po_with_overflow_map_entries(src, 1600)
    r = run([diskiigs, "smartport-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-info succeeded with overflow map_entries")
        return False
    if "Partition map entry count out of range" not in merged:
        print("  FAIL: expected overflow map_entries diagnostics missing")
        return False
    print("  PASS")
    return True


def test_smartport_extract_fails_on_overflow_map_entries(diskiigs: str, tmpdir: str) -> bool:
    print("Test 35: smartport-extract fails on overflow partition-map entry count...")
    src = os.path.join(tmpdir, "smartport_overflow_entries_extract.po")
    out_dir = os.path.join(tmpdir, "smartport_overflow_entries_extract_out")
    write_po_with_overflow_map_entries(src, 1600)
    r = run([diskiigs, "smartport-extract", src, out_dir])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-extract succeeded with overflow map_entries")
        return False
    if "Partition map entry count out of range" not in merged:
        print("  FAIL: expected overflow map_entries diagnostics missing")
        return False
    if os.path.isdir(out_dir) and any(os.scandir(out_dir)):
        print("  FAIL: smartport-extract wrote artifacts for overflow map_entries image")
        return False
    print("  PASS")
    return True


def test_smartport_info_fails_on_bad_map_entry_signature(diskiigs: str, tmpdir: str) -> bool:
    print("Test 36: smartport-info fails on bad map entry signature...")
    src = os.path.join(tmpdir, "smartport_bad_map_sig.po")
    write_po_with_bad_map_entry_signature(src, 1600)
    r = run([diskiigs, "smartport-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-info succeeded with bad map entry signature")
        return False
    if "bad signature at entry" not in merged:
        print("  FAIL: expected bad-signature diagnostics missing")
        return False
    print("  PASS")
    return True


def test_smartport_extract_fails_on_bad_map_entry_signature(diskiigs: str, tmpdir: str) -> bool:
    print("Test 37: smartport-extract fails on bad map entry signature with no artifacts...")
    src = os.path.join(tmpdir, "smartport_bad_map_sig_extract.po")
    out_dir = os.path.join(tmpdir, "smartport_bad_map_sig_extract_out")
    write_po_with_bad_map_entry_signature(src, 1600)
    r = run([diskiigs, "smartport-extract", src, out_dir])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-extract succeeded with bad map entry signature")
        return False
    if "Invalid partition map signature at entry" not in merged:
        print("  FAIL: expected bad-signature extraction diagnostics missing")
        return False
    if os.path.isdir(out_dir) and any(os.scandir(out_dir)):
        print("  FAIL: smartport-extract wrote artifacts before map validation failure")
        return False
    print("  PASS")
    return True


def test_smartport_build_rejects_output_input_path_collision(diskiigs: str, tmpdir: str) -> bool:
    print("Test 38: smartport-build rejects output/input path collision...")
    part = os.path.join(tmpdir, "smartport_collision_part.po")
    write_prodos_partition_payload(part, 8, 0x70)
    with open(part, "rb") as f:
        before = f.read()
    r = run([diskiigs, "smartport-build", part, part])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-build accepted output path equal to input path")
        return False
    if "Output path must differ from all partition input paths" not in merged:
        print("  FAIL: expected path-collision diagnostics missing")
        return False
    with open(part, "rb") as f:
        after = f.read()
    if after != before:
        print("  FAIL: input partition file was modified despite rejection")
        return False
    print("  PASS")
    return True


def test_smartport_build_rejects_alias_path_collision(diskiigs: str, tmpdir: str) -> bool:
    print("Test 39: smartport-build rejects alias path collision (.\\ same file)...")
    part = os.path.join(tmpdir, "smartport_collision_alias.po")
    write_prodos_partition_payload(part, 8, 0x60)
    with open(part, "rb") as f:
        before = f.read()

    alias_output = os.path.join(tmpdir, ".", "smartport_collision_alias.po")
    r = run([diskiigs, "smartport-build", alias_output, part])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-build accepted alias output path colliding with input")
        return False
    if "Output path must differ from all partition input paths" not in merged:
        print("  FAIL: expected alias-collision diagnostics missing")
        return False

    if not os.path.exists(part):
        print("  FAIL: input partition file disappeared after alias-collision rejection")
        return False
    with open(part, "rb") as f:
        after = f.read()
    if after != before:
        print("  FAIL: input partition file changed after alias-collision rejection")
        return False
    print("  PASS")
    return True


def test_info_invalid_map_reports_not_block_device(diskiigs: str, tmpdir: str) -> bool:
    print("Test 40: info marks invalid partition map as not a block device...")
    src = os.path.join(tmpdir, "smartport_info_bad_map.po")
    write_po_with_bad_map_entry_signature(src, 1600)
    r = run([diskiigs, "info", src])
    out = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0:
        print("  FAIL: info failed on readable image with invalid partition map")
        return False
    if "Partition map: invalid (bad signature at entry" not in out:
        print("  FAIL: expected invalid map diagnostics missing from info")
        return False
    if "Block device: no (invalid Apple partition map)" not in out:
        print("  FAIL: expected invalid-map block-device classification missing")
        return False
    if "Block device: possible (size > 140K, no Apple partition map detected)" in out:
        print("  FAIL: info still reports ambiguous block-device status on invalid map")
        return False
    print("  PASS")
    return True


def test_smartport_info_fails_on_overlapping_partitions(diskiigs: str, tmpdir: str) -> bool:
    print("Test 41: smartport-info fails on overlapping partition ranges...")
    src = os.path.join(tmpdir, "smartport_overlap.po")
    write_po_with_overlapping_partitions(src, 1600)
    r = run([diskiigs, "smartport-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-info succeeded on overlapping partitions")
        return False
    if "overlaps entry" not in merged:
        print("  FAIL: expected overlap diagnostics missing")
        return False
    print("  PASS")
    return True


def test_smartport_extract_fails_on_overlapping_partitions(diskiigs: str, tmpdir: str) -> bool:
    print("Test 42: smartport-extract fails on overlapping partition ranges...")
    src = os.path.join(tmpdir, "smartport_overlap_extract.po")
    out_dir = os.path.join(tmpdir, "smartport_overlap_extract_out")
    write_po_with_overlapping_partitions(src, 1600)
    r = run([diskiigs, "smartport-extract", src, out_dir, "--all"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-extract succeeded on overlapping partitions")
        return False
    if "overlaps entry" not in merged:
        print("  FAIL: expected overlap diagnostics missing in extract")
        return False
    if os.path.isdir(out_dir) and any(os.scandir(out_dir)):
        print("  FAIL: extract wrote artifacts despite overlap failure")
        return False
    print("  PASS")
    return True


def test_smartport_info_fails_on_inconsistent_logical_span(diskiigs: str, tmpdir: str) -> bool:
    print("Test 43: smartport-info fails on inconsistent logical span...")
    src = os.path.join(tmpdir, "smartport_bad_logical.po")
    write_po_with_inconsistent_logical_span(src, 1600)
    r = run([diskiigs, "smartport-info", src])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-info succeeded on inconsistent logical span")
        return False
    if "logical range" not in merged or "inconsistent" not in merged:
        print("  FAIL: expected logical-span diagnostics missing")
        return False
    print("  PASS")
    return True


def test_smartport_extract_fails_on_inconsistent_logical_span(diskiigs: str, tmpdir: str) -> bool:
    print("Test 44: smartport-extract fails on inconsistent logical span...")
    src = os.path.join(tmpdir, "smartport_bad_logical_extract.po")
    out_dir = os.path.join(tmpdir, "smartport_bad_logical_extract_out")
    write_po_with_inconsistent_logical_span(src, 1600)
    r = run([diskiigs, "smartport-extract", src, out_dir, "--all"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode == 0:
        print("  FAIL: smartport-extract succeeded on inconsistent logical span")
        return False
    if "logical range" not in merged or "inconsistent" not in merged:
        print("  FAIL: expected logical-span diagnostics missing in extract")
        return False
    if os.path.isdir(out_dir) and any(os.scandir(out_dir)):
        print("  FAIL: extract wrote artifacts despite logical-span failure")
        return False
    print("  PASS")
    return True


def test_smartport_verify_json_and_failures(diskiigs: str, tmpdir: str) -> bool:
    print("Test 45: smartport-verify emits JSON and fails on invalid maps...")
    valid_src = os.path.join(tmpdir, "smartport_verify_valid.po")
    invalid_src = os.path.join(tmpdir, "smartport_verify_invalid.po")
    write_po_with_prodos_partition(valid_src, 1600, 10, 16)
    write_po_with_bad_map_entry_signature(invalid_src, 1600)

    rv = run([diskiigs, "smartport-verify", valid_src, "--json"])
    if rv.returncode != 0:
        print("  FAIL: smartport-verify failed on valid map")
        return False
    obj_v = parse_last_json_object((rv.stdout or "") + "\n" + (rv.stderr or ""))
    if not isinstance(obj_v, dict) or obj_v.get("valid") is not True:
        print("  FAIL: smartport-verify JSON missing valid=true")
        return False
    if obj_v.get("map_entries") != 2:
        print("  FAIL: smartport-verify JSON map_entries mismatch")
        return False

    ri = run([diskiigs, "smartport-verify", invalid_src, "--json"])
    if ri.returncode == 0:
        print("  FAIL: smartport-verify succeeded on invalid map")
        return False
    obj_i = parse_last_json_object((ri.stdout or "") + "\n" + (ri.stderr or ""))
    if not isinstance(obj_i, dict) or obj_i.get("valid") is not False:
        print("  FAIL: smartport-verify JSON missing valid=false")
        return False
    if "error" not in obj_i:
        print("  FAIL: smartport-verify JSON missing error details")
        return False
    print("  PASS")
    return True


def test_smartport_build_manifest_roundtrip(diskiigs: str, tmpdir: str) -> bool:
    print("Test 46: smartport-build --manifest roundtrips explicit layout...")
    part1 = os.path.join(tmpdir, "manifest_part1.po")
    part2 = os.path.join(tmpdir, "manifest_part2.po")
    manifest = os.path.join(tmpdir, "smartport_manifest.json")
    out = os.path.join(tmpdir, "smartport_manifest_out.po")
    extract_dir = os.path.join(tmpdir, "smartport_manifest_extract")
    write_prodos_partition_payload(part1, 8, 0x31)
    write_prodos_partition_payload(part2, 12, 0x91)
    write_smartport_manifest(manifest, [
        {"path": part1, "name": "MAINA", "type": "Apple_PRODOS", "start_block": 20},
        {"path": part2, "name": "MAINB", "type": "Apple_PRODOS", "start_block": 40},
    ])

    rb = run([diskiigs, "smartport-build", out, "--manifest", manifest])
    merged_build = (rb.stdout or "") + "\n" + (rb.stderr or "")
    if rb.returncode != 0:
        print("  FAIL: smartport-build --manifest failed")
        return False
    if "MAINA" not in merged_build or "MAINB" not in merged_build:
        print("  FAIL: manifest names not reflected in build output")
        return False

    ri = run([diskiigs, "smartport-info", out])
    merged_info = (ri.stdout or "") + "\n" + (ri.stderr or "")
    if ri.returncode != 0:
        print("  FAIL: smartport-info failed on manifest-built image")
        return False
    if "Partition map: entries=3" not in merged_info:
        print("  FAIL: manifest-built image missing expected entry count")
        return False
    if "MAINA" not in merged_info or "MAINB" not in merged_info:
        print("  FAIL: manifest-built image missing explicit partition names")
        return False

    re = run([diskiigs, "smartport-extract", out, extract_dir])
    merged_extract = (re.stdout or "") + "\n" + (re.stderr or "")
    if re.returncode != 0:
        print("  FAIL: smartport-extract failed on manifest-built image")
        return False
    if "Partition extract summary: extracted=2" not in merged_extract:
        print("  FAIL: manifest-built extraction summary mismatch")
        return False
    files = [name for name in os.listdir(extract_dir) if name.endswith(".po")]
    if len(files) != 2:
        print("  FAIL: expected two extracted partitions from manifest build")
        return False
    actual_payloads = []
    for name in files:
        with open(os.path.join(extract_dir, name), "rb") as f:
            actual_payloads.append(f.read())
    expected_payloads = []
    with open(part1, "rb") as f:
        expected_payloads.append(f.read())
    with open(part2, "rb") as f:
        expected_payloads.append(f.read())
    if sorted(actual_payloads) != sorted(expected_payloads):
        print("  FAIL: manifest build extracted payloads mismatch")
        return False
    print("  PASS")
    return True


def test_smartport_build_manifest_overlap_rejected(diskiigs: str, tmpdir: str) -> bool:
    print("Test 47: smartport-build --manifest rejects overlapping starts...")
    part1 = os.path.join(tmpdir, "manifest_overlap_part1.po")
    part2 = os.path.join(tmpdir, "manifest_overlap_part2.po")
    manifest = os.path.join(tmpdir, "smartport_manifest_overlap.json")
    out = os.path.join(tmpdir, "smartport_manifest_overlap_out.po")
    write_prodos_partition_payload(part1, 8, 0x41)
    write_prodos_partition_payload(part2, 12, 0xA1)
    write_smartport_manifest(manifest, [
        {"path": part1, "start_block": 20},
        {"path": part2, "start_block": 24},
    ])
    rb = run([diskiigs, "smartport-build", out, "--manifest", manifest])
    merged = (rb.stdout or "") + "\n" + (rb.stderr or "")
    if rb.returncode == 0:
        print("  FAIL: smartport-build --manifest accepted overlapping starts")
        return False
    if "overlap" not in merged.lower():
        print("  FAIL: expected overlap diagnostics missing for manifest build")
        return False
    if os.path.exists(out):
        print("  FAIL: output file exists after manifest overlap rejection")
        return False
    print("  PASS")
    return True


def test_img2_info_fuzz_malformed_headers(diskiigs: str, tmpdir: str) -> bool:
    print("Test 48: img2-info rejects fuzzed malformed 2IMG headers...")
    rng = random.Random(1337)
    for i in range(24):
        path = os.path.join(tmpdir, f"img2_fuzz_{i:02d}.2mg")
        write_valid_crc_2mg(path)
        with open(path, "rb") as f:
            data = bytearray(f.read())
        idx = rng.randrange(4, 60)  # mutate header but not signature/CRC field itself
        data[idx] ^= (1 << rng.randrange(0, 8))
        with open(path, "wb") as f:
            f.write(data)
        r = run([diskiigs, "img2-info", path])
        if r.returncode == 0:
            print(f"  FAIL: fuzz case {i} unexpectedly succeeded")
            return False
    print("  PASS")
    return True


def test_smartport_info_fuzz_corrupted_maps(diskiigs: str, tmpdir: str) -> bool:
    print("Test 49: smartport-info rejects fuzzed corrupted map variants...")
    rng = random.Random(2026)
    base = os.path.join(tmpdir, "smartport_fuzz_base.po")
    write_po_with_prodos_partition(base, 1600, 10, 16)
    with open(base, "rb") as f:
        base_data = bytearray(f.read())

    for i in range(24):
        data = bytearray(base_data)
        op = i % 4
        if op == 0:
            # Corrupt map signature in block 1
            data[512] ^= 0xFF
        elif op == 1:
            # Inflate map_entries beyond bounds
            struct.pack_into(">I", data, 512 + 4, 50000)
        elif op == 2:
            # Corrupt second entry signature
            data[1024] ^= 0xAA
        else:
            # The map occupies [1, 3): block 3 is adjacent, not overlapping.
            # Previously that valid case failed only because its logical start
            # was an unrelated stale absolute address (ledger DSK-08).
            struct.pack_into(">I", data, 1024 + 8, 1 + rng.randrange(0, 2))
        path = os.path.join(tmpdir, f"smartport_fuzz_{i:02d}.po")
        with open(path, "wb") as f:
            f.write(data)
        r = run([diskiigs, "smartport-info", path])
        if r.returncode == 0:
            print(f"  FAIL: fuzz map case {i} unexpectedly succeeded")
            return False
    print("  PASS")
    return True


def test_title_fixture_manifest(diskiigs: str, manifest_path: str) -> bool:
    print("Test 50: title fixture manifest corpus checks...")
    if not manifest_path or not os.path.exists(manifest_path):
        print("  SKIP: no title fixture manifest present")
        return True
    try:
        with open(manifest_path, "r", encoding="utf-8") as f:
            manifest = json.load(f)
    except Exception as e:
        print(f"  FAIL: cannot parse title fixture manifest: {e}")
        return False

    fixtures = manifest.get("fixtures")
    if not isinstance(fixtures, list):
        print("  FAIL: title fixture manifest missing fixtures list")
        return False
    min_executed = int(manifest.get("min_executed", 1))
    manifest_dir = os.path.dirname(os.path.abspath(manifest_path))
    executed = 0

    for idx, fixture in enumerate(fixtures):
        if not isinstance(fixture, dict):
            print(f"  FAIL: fixture {idx+1} is not an object")
            return False
        rel_path = fixture.get("path")
        if not isinstance(rel_path, str) or not rel_path:
            print(f"  FAIL: fixture {idx+1} missing path")
            return False
        required = bool(fixture.get("required", False))
        checks = fixture.get("checks", [])
        if not isinstance(checks, list):
            print(f"  FAIL: fixture {idx+1} checks must be a list")
            return False
        full_path = rel_path if os.path.isabs(rel_path) else os.path.normpath(os.path.join(manifest_dir, rel_path))
        if not os.path.exists(full_path):
            if required:
                print(f"  FAIL: required fixture missing: {full_path}")
                return False
            continue
        executed += 1
        for check in checks:
            if not isinstance(check, dict):
                print(f"  FAIL: fixture {idx+1} has non-object check")
                return False
            args = check.get("args", [])
            expect_rc = int(check.get("expect_rc", 0))
            contains = check.get("contains", [])
            if not isinstance(args, list) or not all(isinstance(a, str) for a in args):
                print(f"  FAIL: fixture {idx+1} check args must be list[str]")
                return False
            if not isinstance(contains, list):
                print(f"  FAIL: fixture {idx+1} check contains must be list")
                return False
            cmd = [diskiigs] + args + [full_path]
            r = run(cmd)
            merged = (r.stdout or "") + "\n" + (r.stderr or "")
            if r.returncode != expect_rc:
                print(f"  FAIL: fixture check rc mismatch for {full_path}: got {r.returncode}, expected {expect_rc}")
                return False
            for token in contains:
                if token not in merged:
                    print(f"  FAIL: fixture check missing token '{token}' for {full_path}")
                    return False

    if executed < min_executed:
        # AUDIT_REMEDIATION T-4 (2026-04): enforce min_executed instead of
        # silently passing.  Previously this returned True when no fixtures
        # were available, which let CI report "green" while having verified
        # nothing.  If developer assets are legitimately unavailable in a
        # given environment, remove the manifest or set min_executed to 0
        # explicitly — don't quietly degrade the signal.
        print(f"  FAIL: executed fixtures {executed} < minimum {min_executed} "
              f"(set min_executed=0 in the manifest to opt into empty-run passes)")
        return False
    print(f"  PASS (executed {executed} fixture(s))")
    return True


def test_forked_file_extract_returns_data_fork(diskiigs: str, tmpdir: str) -> bool:
    print("Test 51: forked (extended/$5) file mint + extract returns the data fork...")
    disk = os.path.join(tmpdir, "forked.po")
    data_file = os.path.join(tmpdir, "datafork.bin")
    rsrc_file = os.path.join(tmpdir, "rsrcfork.bin")
    out_file = os.path.join(tmpdir, "extracted.bin")
    # Data fork > 512B exercises the sapling path; the resource fork is small
    # (seedling) and DISTINCT, so a wrong-fork read would be caught.
    data_fork = bytes((i * 7 + 1) & 0xFF for i in range(1500))
    rsrc_fork = bytes((0xF0 - i) & 0xFF for i in range(40))
    with open(data_file, "wb") as f:
        f.write(data_fork)
    with open(rsrc_file, "wb") as f:
        f.write(rsrc_fork)

    r = run([diskiigs, "create", disk, "1600", "FORKVOL"])
    if r.returncode != 0:
        print("  FAIL: create volume failed")
        return False
    r = run([diskiigs, "add-forked", disk, data_file, rsrc_file, "WHATS.NEW", "50", "5445"])
    if r.returncode != 0:
        print(f"  FAIL: add-forked failed: {(r.stdout or '') + (r.stderr or '')}")
        return False

    # stat must report the extended storage type ($5), not a plain data file.
    r = run([diskiigs, "stat", disk, "WHATS.NEW"])
    merged = (r.stdout or "") + "\n" + (r.stderr or "")
    if r.returncode != 0 or "Storage: 0x5" not in merged:
        print("  FAIL: stat did not report extended storage type 0x5")
        return False

    # extract must yield the DATA fork bytes (offset $000), not the resource fork.
    r = run([diskiigs, "extract", disk, "WHATS.NEW", out_file])
    if r.returncode != 0 or not os.path.exists(out_file):
        print("  FAIL: extract of forked file failed")
        return False
    with open(out_file, "rb") as f:
        got = f.read()
    if got != data_fork:
        print(f"  FAIL: extracted bytes != data fork (got {len(got)}B, want {len(data_fork)}B)")
        return False
    print("  PASS")
    return True


# ---------------------------------------------------------------------------
# Independent ProDOS walker (a port of the Orchard 6.1 inventory's
# prodos_walk.py).  It shares no code with libdisk: it reads raw image bytes,
# and a ZERO pointer in an index or master index block is a hole of zeros.
# ---------------------------------------------------------------------------
def _pd_blk(img: bytes, n: int) -> bytes:
    b = img[n * 512:(n + 1) * 512]
    return b if len(b) == 512 else bytes(512)


def prodos_walk_fork(img: bytes, storage: int, key: int, eof: int) -> bytes:
    out = bytearray()
    if storage == 1:
        out += _pd_blk(img, key)
    elif storage == 2:
        ib = _pd_blk(img, key)
        for i in range(256):
            n = ib[i] | (ib[256 + i] << 8)
            out += _pd_blk(img, n) if n else bytes(512)
            if len(out) >= eof:
                break
    elif storage == 3:
        mb = _pd_blk(img, key)
        for j in range(128):
            m = mb[j] | (mb[256 + j] << 8)
            if not m:
                out += bytes(512 * 256)
            else:
                ib = _pd_blk(img, m)
                for i in range(256):
                    n = ib[i] | (ib[256 + i] << 8)
                    out += _pd_blk(img, n) if n else bytes(512)
            if len(out) >= eof:
                break
    return bytes(out[:eof])


def prodos_find_entry(img: bytes, path: str):
    """Return (entry_bytes, image_offset) for a '/'-separated ProDOS path."""
    parts = [p for p in path.upper().split("/") if p]
    keyblk = 2
    for depth, want in enumerate(parts):
        b, first, found = keyblk, True, None
        while b and found is None:
            d = _pd_blk(img, b)
            for i in range(13):
                if first and i == 0:
                    continue
                e = d[4 + 39 * i:4 + 39 * (i + 1)]
                st, nl = e[0] >> 4, e[0] & 15
                if st and e[1:1 + nl].decode("ascii", "replace") == want:
                    found = (e, b * 512 + 4 + 39 * i)
                    break
            first = False
            b = struct.unpack_from("<H", d, 2)[0]
        if found is None:
            return None
        if depth == len(parts) - 1:
            return found
        keyblk = struct.unpack_from("<H", found[0], 17)[0]
    return None


def prodos_walk_file(img: bytes, path: str):
    """Return (data_fork, rsrc_fork_or_None, entry) for a file, walked independently."""
    hit = prodos_find_entry(img, path)
    if hit is None:
        return None
    e = hit[0]
    st = e[0] >> 4
    key = struct.unpack_from("<H", e, 17)[0]
    eof = e[21] | (e[22] << 8) | (e[23] << 16)
    if st == 5:
        kb = _pd_blk(img, key)
        de = kb[5] | (kb[6] << 8) | (kb[7] << 16)
        re_ = kb[261] | (kb[262] << 8) | (kb[263] << 16)
        dd = prodos_walk_fork(img, kb[0], struct.unpack_from("<H", kb, 1)[0], de)
        rr = prodos_walk_fork(img, kb[256], struct.unpack_from("<H", kb, 257)[0], re_)
        return dd, rr, e
    return prodos_walk_fork(img, st, key, eof), None, e


GSOS601_IMAGE_SHA256 = "ae7ca90bab81f379c9ff5770d50565e0cbec4f9b633872c2119282e4a0e2778e"
GSOS601_PROFST_SHA256_PREFIX = "eeebd0711f9bf210"


def test_prodos_sparse_extract_matches_walk(diskiigs: str, tmpdir: str) -> bool:
    """A hole in a ProDOS file is a ZERO index pointer and reads as zeros.
    libdisk read block 0 -- the boot block -- for it, so `extract` of a sparse
    file put boot-block bytes in the holes, exit 0."""
    print("Test 52: extract of a sparse ProDOS file matches an independent walk...")
    import hashlib
    disk = os.path.join(tmpdir, "sparse.po")
    src = os.path.join(tmpdir, "sparse_src.bin")
    out = os.path.join(tmpdir, "sparse_out.bin")
    payload = bytes(((i * 37) & 0xFF) | 1 for i in range(6 * 512 - 100))
    with open(src, "wb") as f:
        f.write(payload)
    r = run([diskiigs, "create", disk, "1600", "SPARSE"])
    if r.returncode != 0:
        print("  FAIL: create failed")
        return False
    r = run([diskiigs, "add", disk, src, "HOLEY", "06", "0000"])
    if r.returncode != 0:
        print(f"  FAIL: add failed: {(r.stdout or '') + (r.stderr or '')}")
        return False
    img = bytearray(open(disk, "rb").read())
    img[0:512] = bytes(((0xB0 ^ i) & 0xFF) | 1 for i in range(512))   # visible boot block
    hit = prodos_find_entry(bytes(img), "HOLEY")
    if hit is None or (hit[0][0] >> 4) != 2:
        print("  FAIL: HOLEY is not a sapling on the minted image")
        return False
    ix = struct.unpack_from("<H", hit[0], 17)[0] * 512
    for slot in (1, 2):                                  # punch file blocks 1 and 2
        img[ix + slot] = 0
        img[ix + 256 + slot] = 0
    with open(disk, "wb") as f:
        f.write(img)
    want, _, _ = prodos_walk_file(bytes(img), "HOLEY")
    if any(want[512:3 * 512]):
        print("  FAIL: test walker does not read the punched blocks as zeros")
        return False
    r = run([diskiigs, "extract", disk, "HOLEY", out])
    if r.returncode != 0 or not os.path.exists(out):
        print("  FAIL: extract failed")
        return False
    got = open(out, "rb").read()
    if got != want:
        bad = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), -1)
        boot = got[512:1024] == bytes(img[0:512])
        print(f"  FAIL: extracted sparse file differs from the walk at offset {bad} "
              f"(file block {bad // 512 if bad >= 0 else -1}); hole holds the boot block: {boot}")
        return False

    # Optional: the shipped GS/OS 6.0.1 system disk, where the defect was measured.
    image = os.environ.get("ROSETTA_GSOS601_IMAGE")
    if not image or not os.path.exists(image):
        print(f"  SKIP (declared sub-check): GS/OS 6.0.1 image absent ({image if image else 'ROSETTA_GSOS601_IMAGE unset'}); "
              "set ROSETTA_GSOS601_IMAGE to run the PRO.FST comparison")
        print("  PASS")
        return True
    raw = open(image, "rb").read()
    if hashlib.sha256(raw).hexdigest() != GSOS601_IMAGE_SHA256:
        print(f"  SKIP (declared sub-check): {image} is not the measured image "
              f"(sha256 {GSOS601_IMAGE_SHA256[:8]}...)")
        print("  PASS")
        return True
    want, _, _ = prodos_walk_file(raw, "SYSTEM/FSTS/PRO.FST")
    if hashlib.sha256(want).hexdigest()[:16] != GSOS601_PROFST_SHA256_PREFIX:
        print("  FAIL: test walker disagrees with the measured PRO.FST hash")
        return False
    out2 = os.path.join(tmpdir, "PRO.FST")
    r = run([diskiigs, "extract", image, "SYSTEM/FSTS/PRO.FST", out2])
    if r.returncode != 0:
        print("  FAIL: extract PRO.FST failed")
        return False
    got = open(out2, "rb").read()
    if got != want:
        print(f"  FAIL: PRO.FST sha256 {hashlib.sha256(got).hexdigest()[:16]} != "
              f"independent walk {GSOS601_PROFST_SHA256_PREFIX}")
        return False
    print("  PASS (including GS/OS 6.0.1 PRO.FST)")
    return True


def _read_meta(path: str) -> dict:
    out = {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            if "=" in line:
                k, v = line.rstrip("\n").split("=", 1)
                out[k] = v
    return out


def test_extract_all_keeps_resource_forks(diskiigs: str, tmpdir: str) -> bool:
    """GSOS61-08: extract-all --meta wrote a 0-byte file for an extended ($5)
    file with an empty data fork, never wrote the resource fork anywhere, and
    put the directory entry's EOF (512, the extended key block) in size=.
    The loss was silent, exit 0."""
    print("Test 53: extract-all --meta keeps both forks of an extended file...")
    import hashlib
    disk = os.path.join(tmpdir, "xall.po")
    out_dir = os.path.join(tmpdir, "xall_out")
    data_fork = bytes((i * 13 + 5) & 0xFF for i in range(1500))
    rsrc_fork = bytes((0xC3 ^ (i * 7)) & 0xFF for i in range(2700))
    only_rsrc = bytes((i * 3 + 1) & 0xFF for i in range(700))
    plain = bytes((i * 5) & 0xFF for i in range(900))
    files = {}
    for name, blob in (("d.bin", data_fork), ("r.bin", rsrc_fork),
                       ("o.bin", only_rsrc), ("p.bin", plain)):
        files[name] = os.path.join(tmpdir, "xall_" + name)
        with open(files[name], "wb") as f:
            f.write(blob)
    steps = [
        [diskiigs, "create", disk, "1600", "XALL"],
        [diskiigs, "add-forked", disk, files["d.bin"], files["r.bin"], "BOTH", "B3", "0000"],
        [diskiigs, "add-forked", disk, "-", files["o.bin"], "RSRC.ONLY", "F9", "0000"],
        [diskiigs, "add", disk, files["p.bin"], "PLAIN", "06", "0000"],
        [diskiigs, "mkdir", disk, "SUB"],
        [diskiigs, "add-forked", disk, files["d.bin"], files["r.bin"], "SUB/NESTED", "B3", "0000"],
    ]
    for cmd in steps:
        r = run(cmd)
        if r.returncode != 0:
            print(f"  FAIL: {cmd[1]} failed: {(r.stdout or '') + (r.stderr or '')}")
            return False
    img = open(disk, "rb").read()
    r = run([diskiigs, "extract-all", disk, out_dir, "--meta"])
    if r.returncode != 0:
        print(f"  FAIL: extract-all failed: {(r.stdout or '') + (r.stderr or '')}")
        return False

    ok = True
    for rel, want_d, want_r in (("BOTH", data_fork, rsrc_fork),
                                ("RSRC.ONLY", b"", only_rsrc),
                                ("SUB/NESTED", data_fork, rsrc_fork),
                                ("PLAIN", plain, None)):
        walked = prodos_walk_file(img, rel)
        if walked is None or walked[0] != want_d or walked[1] != want_r:
            print(f"  FAIL: test walker does not read {rel} as written")
            return False
        host = os.path.join(out_dir, *rel.split("/"))
        got_d = open(host, "rb").read() if os.path.exists(host) else None
        if got_d != want_d:
            print(f"  FAIL: {rel}: data fork {None if got_d is None else len(got_d)}B, want {len(want_d)}B")
            ok = False
        rpath = host + ".rsrc"
        if want_r is None:
            if os.path.exists(rpath):
                print(f"  FAIL: {rel}: a plain file grew a resource fork file")
                ok = False
        else:
            got_r = open(rpath, "rb").read() if os.path.exists(rpath) else None
            if got_r != want_r:
                print(f"  FAIL: {rel}: resource fork {'missing' if got_r is None else str(len(got_r)) + 'B'}, "
                      f"want {len(want_r)}B at {os.path.basename(rpath)}")
                ok = False
        meta_path = host + ".meta"
        if not os.path.exists(meta_path):
            print(f"  FAIL: {rel}: no .meta written")
            ok = False
            continue
        meta = _read_meta(meta_path)
        if meta.get("size") != str(len(want_d)):
            print(f"  FAIL: {rel}: meta size={meta.get('size')}, want the data fork EOF {len(want_d)}")
            ok = False
        if want_r is not None:
            if meta.get("rsrc_size") != str(len(want_r)):
                print(f"  FAIL: {rel}: meta rsrc_size={meta.get('rsrc_size')}, want {len(want_r)}")
                ok = False
            if meta.get("storage_type") != "0x5":
                print(f"  FAIL: {rel}: meta storage_type={meta.get('storage_type')}, want 0x5")
                ok = False
        elif "rsrc_size" in meta:
            print(f"  FAIL: {rel}: plain file meta claims a resource fork")
            ok = False
    if not ok:
        return False

    # A sibling literally named <NAME>.RSRC would share the host path on a
    # case-insensitive file system: refuse, never overwrite one with the other.
    col = os.path.join(tmpdir, "xall_col.po")
    for cmd in ([diskiigs, "create", col, "1600", "COL"],
                [diskiigs, "add-forked", col, files["d.bin"], files["r.bin"], "FOO", "B3", "0000"],
                [diskiigs, "add", col, files["p.bin"], "FOO.RSRC", "06", "0000"]):
        if run(cmd).returncode != 0:
            print(f"  FAIL: collision set-up step {cmd[1]} failed")
            return False
    r = run([diskiigs, "extract-all", col, os.path.join(tmpdir, "xall_col_out")])
    if r.returncode == 0:
        print("  FAIL: extract-all succeeded although FOO's resource fork and FOO.RSRC "
              "share a host path")
        return False

    # Optional: SYS.RESOURCES on the shipped GS/OS 6.0.1 disk (empty data fork,
    # 24337-byte resource fork), where the loss was measured.
    image = os.environ.get("ROSETTA_GSOS601_IMAGE")
    if not image or not os.path.exists(image):
        print(f"  SKIP (declared sub-check): GS/OS 6.0.1 image absent ({image if image else 'ROSETTA_GSOS601_IMAGE unset'})")
        print("  PASS")
        return True
    raw = open(image, "rb").read()
    if hashlib.sha256(raw).hexdigest() != GSOS601_IMAGE_SHA256:
        print(f"  SKIP (declared sub-check): {image} is not the measured image")
        print("  PASS")
        return True
    out2 = os.path.join(tmpdir, "xall_gsos")
    r = run([diskiigs, "extract-all", image, out2, "SYSTEM/SYSTEM.SETUP", "--meta"])
    if r.returncode != 0:
        print("  FAIL: extract-all of SYSTEM/SYSTEM.SETUP failed")
        return False
    want_d, want_r, _ = prodos_walk_file(raw, "SYSTEM/SYSTEM.SETUP/SYS.RESOURCES")
    host = os.path.join(out2, "SYS.RESOURCES")
    got_r = open(host + ".rsrc", "rb").read() if os.path.exists(host + ".rsrc") else None
    meta = _read_meta(host + ".meta") if os.path.exists(host + ".meta") else {}
    if (open(host, "rb").read() != want_d or got_r != want_r
            or meta.get("rsrc_size") != str(len(want_r)) or meta.get("size") != str(len(want_d))):
        print(f"  FAIL: SYS.RESOURCES: rsrc {None if got_r is None else len(got_r)}B "
              f"(want {len(want_r)}), meta size={meta.get('size')} rsrc_size={meta.get('rsrc_size')}")
        return False
    print("  PASS (including GS/OS 6.0.1 SYS.RESOURCES)")
    return True


def _nufx_crc16(data: bytes, crc: int = 0) -> int:
    """CRC-16/XMODEM (poly $1021, init 0), the NuFX CRC."""
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def build_nufx_archive(name: bytes, payload: bytes) -> bytes:
    """One-record NuFX (ShrinkIt) archive laid out from the published NuFX
    specification (Apple II File Type Note $E0/$8002), not from diskiigs:

      master header (48 bytes): "NuFile" | master_crc | total_records(u32)
        | create(8) | mod(8) | master_version(u16) | reserved(8)
        | master_eof(u32) | reserved(6)
      record header: "NuFX" | header_crc | attrib_count(u16) | version(u16)
        | total_threads(u32) at +$0A | file_sys_id(u16) | file_sys_info(u16)
        | access(u32) | file_type(u32) | extra_type(u32) | storage_type(u16)
        | create(8) | mod(8) | archive(8) | option_size(u16) [version >= 1]
        | filename_length(u16) as the LAST attribute field
      then total_threads 16-byte thread headers, then the thread data.

    Uses version 3 with no options (attrib_count $3C), a filename thread and an
    uncompressed data-fork thread.  file_sys_info is ':' and access is $E3, the
    values real GS/OS ShrinkIt writes -- they are the bytes at +$10..$13 that a
    reader confusing that word with total_threads would see."""
    when = bytes([0x22, 0x19, 0x09, 0x74, 0x03, 0x01, 0x30, 0x05])
    name_buf = name + bytes(32 - len(name))
    threads = [
        (0x0003, 0x0000, 0x0000, 0, len(name), len(name_buf), name_buf),       # filename
        # A version-3 thread CRC covers the uncompressed data with seed $FFFF
        # (NufxLib kNuInitialThreadCRC); headers use seed 0.
        (0x0002, 0x0000, 0x0000, _nufx_crc16(payload, 0xFFFF), len(payload), len(payload), payload),
    ]
    attrib = bytearray()
    attrib += struct.pack("<H", 3)                    # version
    attrib += struct.pack("<I", len(threads))         # total_threads (+$0A)
    attrib += struct.pack("<H", 1)                    # file_sys_id = ProDOS
    attrib += struct.pack("<H", 0x3A)                 # file_sys_info = ':'
    attrib += struct.pack("<I", 0xE3)                 # access
    attrib += struct.pack("<I", 0x06)                 # file_type BIN
    attrib += struct.pack("<I", 0x2000)               # extra_type
    attrib += struct.pack("<H", 1)                    # storage_type
    attrib += when + when + when                      # create, mod, archive
    attrib += struct.pack("<H", 0)                    # option_size
    attrib += struct.pack("<H", 0)                    # filename_length (name is in a thread)
    attrib_count = 4 + 2 + 2 + len(attrib)
    assert attrib_count == 0x3C
    thread_hdrs = b"".join(struct.pack("<HHHHII", c, f, k, crc, eof, ceof)
                           for c, f, k, crc, eof, ceof, _ in threads)
    after_crc = struct.pack("<H", attrib_count) + bytes(attrib) + thread_hdrs
    record = b"N\xf5F\xd8" + struct.pack("<H", _nufx_crc16(after_crc)) + after_crc
    record += b"".join(t[6] for t in threads)
    master_tail = bytearray()
    master_tail += struct.pack("<I", 1)               # total_records
    master_tail += when + when
    master_tail += struct.pack("<H", 2)               # master_version
    master_tail += bytes(8)
    master_tail += struct.pack("<I", 48 + len(record))
    master_tail += bytes(6)
    master = b"N\xf5F\xe9l\xe5" + struct.pack("<H", _nufx_crc16(bytes(master_tail))) + bytes(master_tail)
    assert len(master) == 48
    return master + record


def test_shk_info_counts_declared_record(diskiigs: str, tmpdir: str) -> bool:
    """ceilings.md Appendix A item 21: shk-info said "Records: 0" for an
    archive whose master header declares one record, and shk-list/-extract
    found nothing in it.  total_threads is the u32 at record +$0A; the parser
    read +$10 (file_sys_info + access), saw $00E3003A threads, and rejected
    every real record."""
    print("Test 54: shk-info/-list/-extract read a spec-layout NuFX record...")
    payload = bytes((i * 29 + 3) & 0xFF for i in range(777))
    src = os.path.join(tmpdir, "spec.shk")
    with open(src, "wb") as f:
        f.write(build_nufx_archive(b"HELLO.BIN", payload))
    r = run([diskiigs, "shk-info", src])
    merged = (r.stdout or "") + (r.stderr or "")
    if r.returncode != 0 or "Records: 1\n" not in (r.stdout or ""):
        print(f"  FAIL: shk-info did not report the declared record:\n{merged}")
        return False
    if "Declared records: 1" not in merged:
        print(f"  FAIL: shk-info does not show the master header's record count:\n{merged}")
        return False
    r = run([diskiigs, "shk-list", src])
    merged = (r.stdout or "") + (r.stderr or "")
    if r.returncode != 0 or 'name="HELLO.BIN"' not in merged or "threads=2" not in merged:
        print(f"  FAIL: shk-list did not list HELLO.BIN with 2 threads:\n{merged}")
        return False
    out_dir = os.path.join(tmpdir, "spec_shk_out")
    r = run([diskiigs, "shk-extract", src, out_dir])
    if r.returncode != 0:
        print(f"  FAIL: shk-extract failed:\n{(r.stdout or '') + (r.stderr or '')}")
        return False
    found = False
    for root, _, names in os.walk(out_dir):
        for n in names:
            if open(os.path.join(root, n), "rb").read() == payload:
                found = True
    if not found:
        print(f"  FAIL: no extracted file holds the data fork; got {os.listdir(out_dir)}")
        return False
    print("  PASS")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description="diskiigs CLI regression tests")
    parser.add_argument("--diskiigs", help="Path to diskiigs executable")
    parser.add_argument("--json", help="Write machine-readable audit report JSON to this path")
    parser.add_argument(
        "--title-fixtures-manifest",
        help="Optional title fixture manifest JSON",
        default=os.path.join(
            os.path.dirname(os.path.abspath(__file__)),
            "title_fixtures_manifest.json",
        ),
    )
    args = parser.parse_args()

    diskiigs = find_diskiigs(args)
    print(f"diskiigs: {diskiigs}")

    with tempfile.TemporaryDirectory(prefix="diskiigs_regression_") as tmpdir:
        tests = [
            ("invalid_2mg_crc_rejected", lambda: test_invalid_2mg_crc_rejected(diskiigs, tmpdir)),
            ("valid_2mg_crc_accepts", lambda: test_valid_2mg_crc_accepts(diskiigs, tmpdir)),
            ("large_raw_image_block_device_message", lambda: test_large_raw_image_block_device_message(diskiigs, tmpdir)),
            ("nib_convert_warning_parity", lambda: test_nib_convert_warning_parity(diskiigs, tmpdir)),
            ("woz_convert_warning_parity", lambda: test_woz_convert_warning_parity(diskiigs, tmpdir)),
            ("nib_convert_no_mismatch_warning_when_matching", lambda: test_nib_convert_no_mismatch_warning_when_matching(diskiigs, tmpdir)),
            ("woz_convert_no_mismatch_warning_when_matching", lambda: test_woz_convert_no_mismatch_warning_when_matching(diskiigs, tmpdir)),
            ("shk_extract_empty_archive_fails", lambda: test_shk_extract_empty_archive_fails(diskiigs, tmpdir)),
            ("shk_list_empty_archive_fails", lambda: test_shk_list_empty_archive_fails(diskiigs, tmpdir)),
            ("dos33_info_invalid_image_fails", lambda: test_dos33_info_invalid_image_fails(diskiigs, tmpdir)),
            ("dos32_info_invalid_image_fails", lambda: test_dos32_info_invalid_image_fails(diskiigs, tmpdir)),
            ("shk_extract_requires_explicit_scan", lambda: test_shk_extract_requires_explicit_scan(diskiigs, tmpdir)),
            ("shk_extract_scan_option_salvages_embedded", lambda: test_shk_extract_scan_option_salvages_embedded(diskiigs, tmpdir)),
            ("img2_info_reports_format", lambda: test_img2_info_reports_format(diskiigs, tmpdir)),
            ("img2_convert_nib_payload_to_nib", lambda: test_img2_convert_nib_payload_to_nib(diskiigs, tmpdir)),
            ("img2_convert_rejects_non_img2", lambda: test_img2_convert_rejects_non_img2(diskiigs, tmpdir)),
            ("img2_repack_roundtrip", lambda: test_img2_repack_roundtrip(diskiigs, tmpdir)),
            ("rwts_scan_json_reports_methods", lambda: test_rwts_scan_json_reports_methods(diskiigs, tmpdir)),
            ("rwts_scan_requires_best_effort_when_unknown", lambda: test_rwts_scan_requires_best_effort_when_unknown(diskiigs, tmpdir)),
            ("rwts_extract_best_effort_writes_fallback", lambda: test_rwts_extract_best_effort_writes_fallback(diskiigs, tmpdir)),
            ("softswitch_scan_detects_events", lambda: test_softswitch_scan_detects_events(diskiigs, tmpdir)),
            ("protect_scan_nib_reports_findings", lambda: test_protect_scan_nib_reports_findings(diskiigs, tmpdir)),
            ("preserve_copy_woz_roundtrip", lambda: test_preserve_copy_woz_roundtrip(diskiigs, tmpdir)),
            ("smartport_info_requires_partition_map", lambda: test_smartport_info_requires_partition_map(diskiigs, tmpdir)),
            ("smartport_info_reports_partition_map", lambda: test_smartport_info_reports_partition_map(diskiigs, tmpdir)),
            ("smartport_extract_requires_partition_map", lambda: test_smartport_extract_requires_partition_map(diskiigs, tmpdir)),
            ("smartport_extract_writes_prodos_partition", lambda: test_smartport_extract_writes_prodos_partition(diskiigs, tmpdir)),
            ("smartport_build_rejects_unaligned_partition", lambda: test_smartport_build_rejects_unaligned_partition(diskiigs, tmpdir)),
            ("smartport_build_roundtrip_partition", lambda: test_smartport_build_roundtrip_partition(diskiigs, tmpdir)),
            ("smartport_build_2mg_roundtrip_partition", lambda: test_smartport_build_2mg_roundtrip_partition(diskiigs, tmpdir)),
            ("smartport_build_multi_partition_roundtrip", lambda: test_smartport_build_multi_partition_roundtrip(diskiigs, tmpdir)),
            ("smartport_extract_all_includes_partition_map", lambda: test_smartport_extract_all_includes_partition_map(diskiigs, tmpdir)),
            ("smartport_extract_fails_on_invalid_partition_range", lambda: test_smartport_extract_fails_on_invalid_partition_range(diskiigs, tmpdir)),
            ("smartport_info_fails_on_overflow_map_entries", lambda: test_smartport_info_fails_on_overflow_map_entries(diskiigs, tmpdir)),
            ("smartport_extract_fails_on_overflow_map_entries", lambda: test_smartport_extract_fails_on_overflow_map_entries(diskiigs, tmpdir)),
            ("smartport_info_fails_on_bad_map_entry_signature", lambda: test_smartport_info_fails_on_bad_map_entry_signature(diskiigs, tmpdir)),
            ("smartport_extract_fails_on_bad_map_entry_signature", lambda: test_smartport_extract_fails_on_bad_map_entry_signature(diskiigs, tmpdir)),
            ("smartport_build_rejects_output_input_path_collision", lambda: test_smartport_build_rejects_output_input_path_collision(diskiigs, tmpdir)),
            ("smartport_build_rejects_alias_path_collision", lambda: test_smartport_build_rejects_alias_path_collision(diskiigs, tmpdir)),
            ("info_invalid_map_reports_not_block_device", lambda: test_info_invalid_map_reports_not_block_device(diskiigs, tmpdir)),
            ("smartport_info_fails_on_overlapping_partitions", lambda: test_smartport_info_fails_on_overlapping_partitions(diskiigs, tmpdir)),
            ("smartport_extract_fails_on_overlapping_partitions", lambda: test_smartport_extract_fails_on_overlapping_partitions(diskiigs, tmpdir)),
            ("smartport_info_fails_on_inconsistent_logical_span", lambda: test_smartport_info_fails_on_inconsistent_logical_span(diskiigs, tmpdir)),
            ("smartport_extract_fails_on_inconsistent_logical_span", lambda: test_smartport_extract_fails_on_inconsistent_logical_span(diskiigs, tmpdir)),
            ("smartport_verify_json_and_failures", lambda: test_smartport_verify_json_and_failures(diskiigs, tmpdir)),
            ("smartport_build_manifest_roundtrip", lambda: test_smartport_build_manifest_roundtrip(diskiigs, tmpdir)),
            ("smartport_build_manifest_overlap_rejected", lambda: test_smartport_build_manifest_overlap_rejected(diskiigs, tmpdir)),
            ("img2_info_fuzz_malformed_headers", lambda: test_img2_info_fuzz_malformed_headers(diskiigs, tmpdir)),
            ("smartport_info_fuzz_corrupted_maps", lambda: test_smartport_info_fuzz_corrupted_maps(diskiigs, tmpdir)),
            ("title_fixture_manifest", lambda: test_title_fixture_manifest(diskiigs, args.title_fixtures_manifest)),
            ("forked_file_extract_returns_data_fork", lambda: test_forked_file_extract_returns_data_fork(diskiigs, tmpdir)),
            ("prodos_sparse_extract_matches_walk", lambda: test_prodos_sparse_extract_matches_walk(diskiigs, tmpdir)),
            ("extract_all_keeps_resource_forks", lambda: test_extract_all_keeps_resource_forks(diskiigs, tmpdir)),
            ("shk_info_counts_declared_record", lambda: test_shk_info_counts_declared_record(diskiigs, tmpdir)),
        ]
        details = []
        for name, fn in tests:
            ok = fn()
            details.append({"name": name, "passed": bool(ok)})

    passed = sum(1 for r in details if r["passed"])
    total = len(details)
    print(f"Results: {passed}/{total} tests passed")
    if args.json:
        report = {
            "suite": "diskiigs_cli_regression",
            "tool": diskiigs,
            "passed": passed,
            "total": total,
            "all_passed": passed == total,
            "tests": details,
            "title_fixtures_manifest": args.title_fixtures_manifest,
        }
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=2)

    if passed != total:
        print("SOME TESTS FAILED")
        return 1
    print("ALL TESTS PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
