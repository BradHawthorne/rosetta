#!/usr/bin/env python3
"""
Differential Analysis: ROM 03 Bank $FF vs ROM 04 Bank $FF

Compares firmware banks to:
1. Find version strings and date stamps
2. Identify identical code regions (can copy annotations directly)
3. Find shifted code (same code at different offset)
4. Locate genuinely different regions

Usage:
    python analyze_bank_ff_diff.py <rom03.bin> <rom04.bin>

Or with just ROM 03 (uses internal ROM 04 reference data):
    python analyze_bank_ff_diff.py <rom03.bin>
"""

import sys
import hashlib
from pathlib import Path
from dataclasses import dataclass
from typing import Optional
import re

# Bank $FF is at offset 0x30000 in a 256KB ROM (or 0x10000 in 128KB ROM)
BANK_FF_OFFSET_256K = 0x30000
BANK_SIZE = 0x10000  # 64KB


@dataclass
class VersionInfo:
    """Extracted version information from firmware."""
    rom_version: str = ""
    date_string: str = ""
    copyright: str = ""
    offset: int = 0
    context: bytes = b""


@dataclass
class CodeRegion:
    """A region of code with analysis info."""
    start: int
    end: int
    name: str
    match_type: str  # "identical", "shifted", "different"
    rom03_offset: Optional[int] = None
    rom04_offset: Optional[int] = None
    shift_delta: int = 0
    similarity: float = 0.0


def extract_bank_ff(rom_data: bytes) -> bytes:
    """Extract Bank $FF from ROM image."""
    if len(rom_data) == 256 * 1024:
        return rom_data[BANK_FF_OFFSET_256K:BANK_FF_OFFSET_256K + BANK_SIZE]
    elif len(rom_data) == 128 * 1024:
        return rom_data[0x10000:0x10000 + BANK_SIZE]
    elif len(rom_data) == BANK_SIZE:
        return rom_data  # Already just Bank $FF
    else:
        raise ValueError(f"Unexpected ROM size: {len(rom_data)} bytes")


def find_strings(data: bytes, min_length: int = 4) -> list[tuple[int, str]]:
    """Find printable ASCII strings in binary data."""
    strings = []
    current = []
    start = 0

    for i, b in enumerate(data):
        if 0x20 <= b <= 0x7E:  # Printable ASCII
            if not current:
                start = i
            current.append(chr(b))
        else:
            if len(current) >= min_length:
                strings.append((start, ''.join(current)))
            current = []

    if len(current) >= min_length:
        strings.append((start, ''.join(current)))

    return strings


def find_version_info(data: bytes) -> list[VersionInfo]:
    """Find version strings and date stamps in firmware."""
    versions = []
    strings = find_strings(data, min_length=4)

    for offset, s in strings:
        info = VersionInfo(offset=offset)
        s_lower = s.lower()

        # Look for ROM version patterns
        if 'rom' in s_lower and any(c.isdigit() for c in s):
            info.rom_version = s
            info.context = data[max(0, offset-16):offset+len(s)+16]
            versions.append(info)

        # Look for date patterns (e.g., "1989", "89/", "03/15/89")
        if re.search(r'(19[89]\d|[89]\d[/\-])', s):
            info.date_string = s
            info.context = data[max(0, offset-16):offset+len(s)+16]
            versions.append(info)

        # Look for copyright
        if 'apple' in s_lower or 'copyright' in s_lower or '(c)' in s_lower:
            info.copyright = s
            info.context = data[max(0, offset-16):offset+len(s)+16]
            versions.append(info)

        # Look for component names
        if any(name in s_lower for name in ['monitor', 'serial', 'smartport', 'applesoft', 'diagnostic']):
            info.rom_version = s  # Use as identifier
            info.context = data[max(0, offset-16):offset+len(s)+16]
            versions.append(info)

    return versions


def find_identical_regions(data1: bytes, data2: bytes, min_size: int = 64) -> list[tuple[int, int]]:
    """Find regions that are byte-identical between two banks."""
    identical = []
    i = 0

    while i < min(len(data1), len(data2)):
        if data1[i] == data2[i]:
            start = i
            while i < min(len(data1), len(data2)) and data1[i] == data2[i]:
                i += 1
            if i - start >= min_size:
                identical.append((start, i))
        else:
            i += 1

    return identical


def find_shifted_regions(data1: bytes, data2: bytes, window: int = 256, min_match: int = 64) -> list[tuple[int, int, int]]:
    """
    Find code regions that exist in both but at different offsets.

    Returns: list of (offset_in_data1, offset_in_data2, length)
    """
    shifted = []

    # Sample windows from data1 and search for them in data2
    step = min_match
    for i in range(0, len(data1) - window, step):
        pattern = data1[i:i + window]

        # Skip if this region is mostly zeros or fill
        if pattern.count(0) > window * 0.8:
            continue

        # Search in data2
        pos = data2.find(pattern)
        if pos != -1 and pos != i:  # Found at different offset
            # Extend match forward
            match_len = window
            while (i + match_len < len(data1) and
                   pos + match_len < len(data2) and
                   data1[i + match_len] == data2[pos + match_len]):
                match_len += 1

            if match_len >= min_match:
                shifted.append((i, pos, match_len))

    # Merge overlapping regions
    if shifted:
        shifted.sort()
        merged = [shifted[0]]
        for curr in shifted[1:]:
            prev = merged[-1]
            if curr[0] <= prev[0] + prev[2]:  # Overlapping
                # Extend previous region
                new_len = max(prev[2], curr[0] - prev[0] + curr[2])
                merged[-1] = (prev[0], prev[1], new_len)
            else:
                merged.append(curr)
        return merged

    return shifted


def calculate_similarity(data1: bytes, data2: bytes) -> float:
    """Calculate byte-level similarity between two data blocks."""
    if len(data1) != len(data2):
        return 0.0
    matches = sum(1 for a, b in zip(data1, data2) if a == b)
    return matches / len(data1)


def analyze_components(rom03_ff: bytes, rom04_ff: bytes) -> dict:
    """
    Analyze known firmware components.

    ROM 04 Bank $FF layout (from documentation):
    - $FF0000: Serial Driver (7174 bytes)
    - $FF1C06: AppleTalk stub (3 bytes)
    - $FF3400: AD 3.5" Driver (8704 bytes)
    - $FF5600: SmartPort (3584 bytes)
    - $FF6400: Diagnostics (4608 bytes)
    - $FF7600: Monitor (18944 bytes)
    - $FFC000: Slot ROMs ($C0-$C7, 256 bytes each)
    - $FFC800: Video Firmware (2048 bytes)
    - $FFD000: Applesoft BASIC (12288 bytes)
    """

    components = {
        "Serial": {"start": 0x0000, "size": 0x1C06, "rom04_end": 0x1C06},
        "AppleTalk": {"start": 0x1C06, "size": 0x03, "rom04_end": 0x1C09},
        "AD35": {"start": 0x3400, "size": 0x2200, "rom04_end": 0x5600},
        "SmartPort": {"start": 0x5600, "size": 0x0E00, "rom04_end": 0x6400},
        "Diagnostics": {"start": 0x6400, "size": 0x1200, "rom04_end": 0x7600},
        "Monitor": {"start": 0x7600, "size": 0x4A00, "rom04_end": 0xC000},
        "SlotROMs": {"start": 0xC000, "size": 0x0800, "rom04_end": 0xC800},
        "VideoFW": {"start": 0xC800, "size": 0x0800, "rom04_end": 0xD000},
        "Applesoft": {"start": 0xD000, "size": 0x3000, "rom04_end": 0x10000},
    }

    results = {}
    for name, info in components.items():
        start = info["start"]
        size = info["size"]

        rom03_region = rom03_ff[start:start + size]
        rom04_region = rom04_ff[start:start + size]

        similarity = calculate_similarity(rom03_region, rom04_region)

        # Check if identical
        if rom03_region == rom04_region:
            match_type = "identical"
        elif similarity > 0.95:
            match_type = "nearly_identical"
        elif similarity > 0.7:
            match_type = "similar"
        else:
            match_type = "different"

        results[name] = {
            "start": start,
            "size": size,
            "similarity": similarity,
            "match_type": match_type,
            "rom03_hash": hashlib.md5(rom03_region).hexdigest()[:12],
            "rom04_hash": hashlib.md5(rom04_region).hexdigest()[:12],
        }

    return results


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)

    rom03_path = Path(sys.argv[1])
    rom04_path = Path(sys.argv[2]) if len(sys.argv) > 2 else None

    print("=" * 70)
    print("ROM 03 vs ROM 04 Bank $FF Differential Analysis")
    print("=" * 70)

    # Load ROM 03
    print(f"\nLoading ROM 03: {rom03_path}")
    rom03_data = rom03_path.read_bytes()
    rom03_ff = extract_bank_ff(rom03_data)
    print(f"  Bank $FF size: {len(rom03_ff)} bytes")
    print(f"  Bank $FF MD5:  {hashlib.md5(rom03_ff).hexdigest()[:16]}")

    # Load ROM 04 (or use reference)
    if rom04_path:
        print(f"\nLoading ROM 04: {rom04_path}")
        rom04_data = rom04_path.read_bytes()
        rom04_ff = extract_bank_ff(rom04_data)
    else:
        print("\nNo ROM 04 provided - analysis will be ROM 03 only")
        rom04_ff = None

    if rom04_ff:
        print(f"  Bank $FF size: {len(rom04_ff)} bytes")
        print(f"  Bank $FF MD5:  {hashlib.md5(rom04_ff).hexdigest()[:16]}")

    # Find version strings in ROM 03
    print("\n" + "-" * 70)
    print("VERSION STRINGS AND IDENTIFIERS (ROM 03)")
    print("-" * 70)

    versions = find_version_info(rom03_ff)
    for v in versions:
        if v.rom_version:
            print(f"  ${v.offset:04X}: ROM Version: {v.rom_version}")
        if v.date_string:
            print(f"  ${v.offset:04X}: Date: {v.date_string}")
        if v.copyright:
            print(f"  ${v.offset:04X}: Copyright: {v.copyright}")

    if rom04_ff:
        print("\n" + "-" * 70)
        print("VERSION STRINGS AND IDENTIFIERS (ROM 04)")
        print("-" * 70)

        versions = find_version_info(rom04_ff)
        for v in versions:
            if v.rom_version:
                print(f"  ${v.offset:04X}: ROM Version: {v.rom_version}")
            if v.date_string:
                print(f"  ${v.offset:04X}: Date: {v.date_string}")
            if v.copyright:
                print(f"  ${v.offset:04X}: Copyright: {v.copyright}")

    if rom04_ff:
        # Component-by-component analysis
        print("\n" + "-" * 70)
        print("COMPONENT ANALYSIS")
        print("-" * 70)

        results = analyze_components(rom03_ff, rom04_ff)

        print(f"\n{'Component':<15} {'Offset':<10} {'Size':<8} {'Similarity':<12} {'Status'}")
        print("-" * 65)

        for name, info in results.items():
            status_icon = {
                "identical": "[IDENTICAL]",
                "nearly_identical": "[~SAME]",
                "similar": "[SIMILAR]",
                "different": "[DIFFERENT]"
            }.get(info["match_type"], "?")

            print(f"{name:<15} ${info['start']:04X}      {info['size']:<8} {info['similarity']*100:>6.1f}%      {status_icon}")

        # Find identical regions
        print("\n" + "-" * 70)
        print("IDENTICAL REGIONS (can copy ROM 04 annotations directly)")
        print("-" * 70)

        identical = find_identical_regions(rom03_ff, rom04_ff, min_size=256)
        total_identical = sum(end - start for start, end in identical)

        for start, end in identical[:20]:  # Show first 20
            print(f"  ${0xFF0000 + start:06X} - ${0xFF0000 + end:06X}  ({end - start:5d} bytes)")

        if len(identical) > 20:
            print(f"  ... and {len(identical) - 20} more regions")

        print(f"\n  Total identical: {total_identical:,} bytes ({total_identical * 100 / BANK_SIZE:.1f}%)")

        # Overall similarity
        overall = calculate_similarity(rom03_ff, rom04_ff)
        print(f"\n" + "=" * 70)
        print(f"OVERALL SIMILARITY: {overall * 100:.1f}%")
        print("=" * 70)

        if overall > 0.95:
            print("\nConclusion: Banks are nearly identical. ROM 04 annotations can be")
            print("applied directly with minimal adjustment.")
        elif overall > 0.80:
            print("\nConclusion: Banks are highly similar. Most ROM 04 annotations can")
            print("be applied, but some components may need offset adjustment.")
        else:
            print("\nConclusion: Significant differences exist. Component-by-component")
            print("analysis needed to map ROM 04 annotations to ROM 03.")


if __name__ == "__main__":
    main()
