#!/usr/bin/env python3
"""
slice_rom.py - Extract banks and components from Apple IIGS ROM images

Usage:
    romiigs-slice <rom_file> [--output-dir <dir>]
    romiigs-slice <rom_file> --bank FF
    romiigs-slice <rom_file> --component smartport
"""

import argparse
import sys
from pathlib import Path

# Bank layout for different ROM sizes
# 128KB ROM (ROM01/ROM03): Banks FE, FF only
# 256KB ROM (ROM04): Banks FC, FD, FE, FF

ROM_128K = 128 * 1024
ROM_256K = 256 * 1024
BANK_SIZE = 64 * 1024

# Bank offsets in 256KB ROM
# Verified by checking CPU vectors at $FFFC:
# - Only offset $30000+$FFFC has valid reset vector ($FA62)
# - This means Bank $FF is at offset $30000, not $20000
BANK_OFFSETS_256K = {
    'FC': 0x00000,   # Toolbox
    'FD': 0x10000,   # Toolbox
    'FE': 0x20000,   # Toolbox (main entry point)
    'FF': 0x30000,   # Firmware (Serial, Diagnostics, Monitor, Applesoft, vectors)
}

# Bank offsets in 128KB ROM (rom.fe.and.ff format)
# FF is first, FE is second (reversed for hardware)
BANK_OFFSETS_128K = {
    'FF': 0x00000,
    'FE': 0x10000,
}

# Component offsets within Bank $FF (from BuildFFROM)
COMPONENTS_FF = {
    'serial':     {'offset': 0x0000, 'size': 0x1C06, 'desc': 'Serial driver'},
    'atpatch':    {'offset': 0x1C06, 'size': 0x17FA, 'desc': 'AppleTalk patch'},
    'ad35driver': {'offset': 0x3400, 'size': 0x2200, 'desc': '3.5" disk driver'},
    'smartport':  {'offset': 0x5600, 'size': 0x0E00, 'desc': 'SmartPort driver'},
    'diag':       {'offset': 0x6400, 'size': 0x1200, 'desc': 'Diagnostics/POST'},
    'monitor':    {'offset': 0x7600, 'size': 0x4A00, 'desc': 'Monitor'},
    'c1xx':       {'offset': 0xC100, 'size': 0x0100, 'desc': 'Serial Port 1 slot ROM'},
    'c2xx':       {'offset': 0xC200, 'size': 0x0100, 'desc': 'Serial Port 2 slot ROM'},
    'c3xx':       {'offset': 0xC300, 'size': 0x0100, 'desc': 'Slot 3 ROM page'},
    'c4xx':       {'offset': 0xC400, 'size': 0x0100, 'desc': 'Slot 4 ROM page'},
    'c5xx':       {'offset': 0xC500, 'size': 0x0100, 'desc': 'SmartPort slot ROM'},
    'c6xx':       {'offset': 0xC600, 'size': 0x0100, 'desc': 'Disk II slot ROM'},
    'c7xx':       {'offset': 0xC700, 'size': 0x0100, 'desc': 'AppleTalk slot ROM'},
    'applesoft':  {'offset': 0xD000, 'size': 0x3000, 'desc': 'Applesoft BASIC'},
}


def detect_rom_type(size):
    """Detect ROM type based on file size."""
    if size == ROM_128K:
        return '128K', BANK_OFFSETS_128K
    elif size == ROM_256K:
        return '256K', BANK_OFFSETS_256K
    else:
        return 'unknown', None


def extract_bank(rom_data, bank_id, offsets):
    """Extract a single bank from ROM data."""
    bank_id = bank_id.upper()
    if bank_id not in offsets:
        raise ValueError(f"Bank {bank_id} not available in this ROM type")

    offset = offsets[bank_id]
    return rom_data[offset:offset + BANK_SIZE]


def extract_component(bank_ff_data, component_name):
    """Extract a component from Bank $FF data."""
    component_name = component_name.lower()
    if component_name not in COMPONENTS_FF:
        raise ValueError(f"Unknown component: {component_name}")

    comp = COMPONENTS_FF[component_name]
    return bank_ff_data[comp['offset']:comp['offset'] + comp['size']]


# --- per-chip deploy split (GW28R8128-class socketable flash) -----------------
# A modern drop-in ROM (Garrett's Workshop GW28R8128 class) carries one
# SST/Microchip 39SF010 parallel flash = 1 Mbit = 0x20000 (128KB) per chip, a
# 1:1 stand-in for the 28-pin mask ROMs the IIgs used. A 256KB ROM 3/4 deploys
# as TWO chips, exactly as the original ROM 3 shipped (341-0728 + 341-0748).
CHIP_SIZE = 0x20000  # 39SF010 = 128KB per physical chip


def split_to_chips(rom_data, chip_order="native"):
    """Split a contiguous IIgs ROM image (FC/FD/FE/FF byte order) into per-chip
    128KB flash images for a socketable modern ROM replacement.

    Returns a list of `bytes`, one per physical chip:
      * 128KB ROM 01 -> [image]  (one chip; standard order FE @0x00000, FF @0x10000).
      * 256KB ROM 03/04 -> [chip1, chip2]:
          chip1 = banks FC+FD = rom[0x00000:0x20000]
                  (== the Asimov dump 'ROM 3 Banks FC-FD - 341-0728').
          chip2, per `chip_order`:
            "native"    -> banks FF+FE = the upper 128KB's two 64KB halves SWAPPED.
                           Reproduces 'ROM 3 Banks FF-FE - 341-0748' byte-for-byte;
                           empirically the order the real ROM 3 socket used (the
                           reset vector $FA62 lands at chip2 offset 0x0FFFC, so
                           bank FF is the FIRST half of the chip).
            "canonical" -> banks FE+FF = a flat rom[0x20000:0x40000] cut (reset
                           vector at chip2 0x1FFFC); for a board that decodes the
                           upper banks contiguously.
      * larger (512KB/1MB) -> N flat 128KB chips cut on 0x20000 boundaries.

    NOTE (open hardware question): which chip2 order a given modern 2-socket ROM 3
    board expects is decode-dependent. "native" matches the historical silicon and
    is round-trip-validated against the real Asimov chip dumps; confirm against the
    target board before burning.
    """
    data = bytes(rom_data)
    n = len(data)
    if n == ROM_128K:
        return [data]
    if n == ROM_256K:
        chip1 = data[0x00000:0x20000]                 # banks FC, FD
        if chip_order == "native":
            fe = data[0x20000:0x30000]
            ff = data[0x30000:0x40000]
            chip2 = ff + fe                            # banks FF, FE  (== 341-0748)
        elif chip_order == "canonical":
            chip2 = data[0x20000:0x40000]              # banks FE, FF
        else:
            raise ValueError(f"unknown chip_order: {chip_order!r}")
        return [chip1, chip2]
    if n % CHIP_SIZE == 0:
        return [data[i:i + CHIP_SIZE] for i in range(0, n, CHIP_SIZE)]
    raise ValueError(
        f"ROM size {n} (0x{n:X}) is not a whole number of {CHIP_SIZE:#x}-byte chips")


def chip_bank_layout(rom_size, chip_order="native"):
    """Describe which banks each chip holds (for deploy reports / manifests)."""
    if rom_size == ROM_128K:
        return [["FE", "FF"]]
    if rom_size == ROM_256K:
        return [["FC", "FD"],
                (["FF", "FE"] if chip_order == "native" else ["FE", "FF"])]
    if rom_size % CHIP_SIZE == 0:
        nbanks = rom_size // BANK_SIZE
        return [[f"+{i}", f"+{i+1}"] for i in range(0, nbanks, 2)]
    return None


def hexdump(data, start_addr=0, length=256):
    """Print hexdump of data."""
    for i in range(0, min(len(data), length), 16):
        addr = start_addr + i
        hex_bytes = ' '.join(f'{b:02X}' for b in data[i:i+16])
        ascii_bytes = ''.join(chr(b) if 32 <= b < 127 else '.' for b in data[i:i+16])
        print(f'{addr:06X}: {hex_bytes:<48} {ascii_bytes}')


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog='romiigs-slice',
        description='Extract banks and components from Apple IIGS ROM'
    )
    parser.add_argument('rom_file', help='Input ROM file')
    parser.add_argument('--output-dir', '-o', default='.', help='Output directory for extracted files')
    parser.add_argument('--bank', '-b', help='Extract specific bank (FC, FD, FE, FF)')
    parser.add_argument('--component', '-c', help='Extract specific component from Bank $FF')
    parser.add_argument('--list', '-l', action='store_true', help='List available components')
    parser.add_argument('--info', '-i', action='store_true', help='Show ROM info')
    parser.add_argument('--hexdump', '-x', action='store_true', help='Hexdump extracted data')
    parser.add_argument('--all', '-a', action='store_true', help='Extract all banks and components')

    args = parser.parse_args(argv)

    if args.list:
        print("Available components in Bank $FF:")
        print(f"{'Name':<12} {'Offset':<8} {'Size':<8} {'Description'}")
        print("-" * 60)
        for name, info in COMPONENTS_FF.items():
            print(f"{name:<12} ${info['offset']:04X}   ${info['size']:04X}   {info['desc']}")
        return 0

    # Read ROM file
    rom_path = Path(args.rom_file)
    if not rom_path.exists():
        print(f"Error: ROM file not found: {rom_path}", file=sys.stderr)
        return 1

    rom_data = rom_path.read_bytes()
    rom_size = len(rom_data)
    rom_type, bank_offsets = detect_rom_type(rom_size)

    if args.info or rom_type == 'unknown':
        print(f"ROM File: {rom_path.name}")
        print(f"Size: {rom_size} bytes ({rom_size // 1024}KB)")
        print(f"Type: {rom_type}")
        if bank_offsets:
            print(f"Banks available: {', '.join(bank_offsets.keys())}")
        else:
            print("Warning: Non-standard ROM size, extraction may not work correctly")

        if rom_type == 'unknown':
            return 1

        if args.info:
            return 0

    output_dir = Path(args.output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)

    # Extract specific bank
    if args.bank:
        bank_data = extract_bank(rom_data, args.bank, bank_offsets)
        if args.hexdump:
            print(f"\nBank ${args.bank.upper()} (first 256 bytes):")
            hexdump(bank_data, 0xFF0000 if args.bank.upper() == 'FF' else 0, 256)
        else:
            out_file = output_dir / f"bank_{args.bank.upper()}.bin"
            out_file.write_bytes(bank_data)
            print(f"Extracted Bank ${args.bank.upper()} to {out_file}")
        return 0

    # Extract specific component
    if args.component:
        bank_ff = extract_bank(rom_data, 'FF', bank_offsets)
        comp_data = extract_component(bank_ff, args.component)
        comp_info = COMPONENTS_FF[args.component.lower()]

        if args.hexdump:
            print(f"\nComponent '{args.component}' ({comp_info['desc']}):")
            print(f"Offset: ${comp_info['offset']:04X}, Size: ${comp_info['size']:04X}")
            hexdump(comp_data, 0xFF0000 + comp_info['offset'], min(len(comp_data), 256))
        else:
            out_file = output_dir / f"{args.component.lower()}.bin"
            out_file.write_bytes(comp_data)
            print(f"Extracted {args.component} to {out_file}")
        return 0

    # Extract all
    if args.all:
        print(f"Extracting all banks and components to {output_dir}/")

        # Extract banks
        for bank_id in bank_offsets.keys():
            bank_data = extract_bank(rom_data, bank_id, bank_offsets)
            out_file = output_dir / f"bank_{bank_id}.bin"
            out_file.write_bytes(bank_data)
            print(f"  Bank ${bank_id} -> {out_file.name}")

        # Extract Bank $FF components
        bank_ff = extract_bank(rom_data, 'FF', bank_offsets)
        comp_dir = output_dir / "components"
        comp_dir.mkdir(exist_ok=True)

        for name, info in COMPONENTS_FF.items():
            comp_data = bank_ff[info['offset']:info['offset'] + info['size']]
            out_file = comp_dir / f"{name}.bin"
            out_file.write_bytes(comp_data)
            print(f"  {name} (${info['offset']:04X}) -> components/{out_file.name}")

        return 0

    # Default: show info
    print(f"ROM: {rom_path.name} ({rom_type})")
    print(f"Use --bank, --component, or --all to extract data")
    print(f"Use --list to see available components")
    return 0


if __name__ == '__main__':
    sys.exit(main())
