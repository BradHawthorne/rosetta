#!/usr/bin/env python3
"""Extract the shipped testrom 2KB region from fullrom2.bin.

gstestrom's author built fullrom2.bin by assembling testrom.asm with
Merlin32 (producing a 2KB binary at org $F800), padding to 62KB of
zeros, appending the 2KB to get a 64KB half, and duplicating that half
to produce the 128KB fullrom2.bin.

For M1a's byte-diff against Rosetta's output, we need just the 2KB
region — offset $F800..$FFFF of the first 64KB half.

Usage:
    extract_testrom_shipped.py <fullrom2.bin> <output.bin>
"""

from __future__ import annotations

import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <fullrom2.bin> <output.bin>", file=sys.stderr)
        return 1

    fullrom = Path(sys.argv[1])
    output = Path(sys.argv[2])

    if not fullrom.exists():
        print(f"Error: fullrom2.bin not found at {fullrom}", file=sys.stderr)
        return 1

    data = fullrom.read_bytes()
    expected_size = 128 * 1024
    if len(data) != expected_size:
        print(
            f"Warning: expected 128KB fullrom2.bin, got {len(data)} bytes",
            file=sys.stderr,
        )

    # Shipped testrom code lives at offset $F800 in the first 64KB half.
    # Per gstestrom's Makefile, that's 62KB zeros + 2KB code = 64KB,
    # duplicated → 128KB.
    region_offset = 0xF800
    region_size = 2048
    if region_offset + region_size > len(data):
        print(
            f"Error: fullrom2.bin too short ({len(data)} bytes) for region extraction",
            file=sys.stderr,
        )
        return 1

    region = data[region_offset:region_offset + region_size]
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(region)
    print(f"Wrote {len(region)} bytes from offset 0x{region_offset:X} to {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
