#!/usr/bin/env python3
"""Verify disassembler output against source listings.

This script compares disassembler output byte-by-byte against known
assembly listing files to ensure 100% accuracy.
"""

import re
import sys
from pathlib import Path
from dataclasses import dataclass
from typing import Optional

# Add src to path
sys.path.insert(0, str(Path(__file__).parent.parent / "src"))

from romiigs.core.rom_file import RomFile
from romiigs.core.disasm import Disassembler


@dataclass
class ListingLine:
    """Parsed line from an assembly listing file."""
    address: int
    bytes: bytes
    mnemonic: str
    operand: str
    source_line: str


def parse_listing_line(line: str) -> Optional[ListingLine]:
    """Parse a line from an AsmIIGS listing file.

    Format: "  123  FF0000 4C 0C 00     QSETUP    JMP   Basic"
             line#  addr   bytes...    label     op    operand
    """
    # Match lines with address and bytes
    # Format: line_num  address  hex_bytes  [label]  mnemonic  [operand]
    pattern = r'^\s*\d+\s+([0-9A-Fa-f]{6})\s+([0-9A-Fa-f]{2}(?:\s+[0-9A-Fa-f]{2})*)\s+(.+)$'
    match = re.match(pattern, line)
    if not match:
        return None

    addr_str, bytes_str, rest = match.groups()
    address = int(addr_str, 16)
    byte_list = bytes.fromhex(bytes_str.replace(' ', ''))

    # Parse mnemonic and operand from rest
    # Skip label if present (labels don't have spaces)
    parts = rest.split()
    if not parts:
        return None

    # Find the mnemonic - it's usually 3 chars (LDA, STX, etc.)
    mnemonic_idx = 0
    for i, part in enumerate(parts):
        if len(part) <= 4 and part.upper() == part:
            # Likely a mnemonic
            if part.upper() in ['LDA', 'STA', 'LDX', 'STX', 'LDY', 'STY',
                                'JMP', 'JSR', 'JSL', 'RTL', 'RTS', 'RTI',
                                'BRA', 'BRL', 'BEQ', 'BNE', 'BCS', 'BCC',
                                'BMI', 'BPL', 'BVS', 'BVC', 'PHA', 'PLA',
                                'PHX', 'PLX', 'PHY', 'PLY', 'PHB', 'PLB',
                                'PHP', 'PLP', 'PHD', 'PLD', 'PHK', 'PEA',
                                'PEI', 'PER', 'AND', 'ORA', 'EOR', 'ADC',
                                'SBC', 'CMP', 'CPX', 'CPY', 'BIT', 'ASL',
                                'LSR', 'ROL', 'ROR', 'INC', 'DEC', 'INX',
                                'DEX', 'INY', 'DEY', 'TAX', 'TXA', 'TAY',
                                'TYA', 'TXS', 'TSX', 'TXY', 'TYX', 'TSC',
                                'TCS', 'TCD', 'TDC', 'XBA', 'XCE', 'SEC',
                                'CLC', 'SEI', 'CLI', 'SED', 'CLD', 'CLV',
                                'SEP', 'REP', 'NOP', 'WDM', 'BRK', 'COP',
                                'WAI', 'STP', 'WDM', 'MVN', 'MVP', 'STZ',
                                'TRB', 'TSB', 'JML', 'DC.B', 'DC.W', 'DCB.B']:
                mnemonic_idx = i
                break

    mnemonic = parts[mnemonic_idx] if mnemonic_idx < len(parts) else ''
    operand = ' '.join(parts[mnemonic_idx+1:]) if mnemonic_idx+1 < len(parts) else ''

    return ListingLine(
        address=address,
        bytes=byte_list,
        mnemonic=mnemonic.upper(),
        operand=operand,
        source_line=line.strip()
    )


def verify_bank(rom: RomFile, bank_num: int, listing_path: Path,
                start_addr: int = 0, end_addr: int = 0) -> dict:
    """Verify disassembler output against a listing file."""

    # Find the bank
    bank_data = None
    base_address = 0
    for bank_id, bank in rom.banks.items():
        if bank_id.value == bank_num:
            bank_data = bank.data
            base_address = bank.address
            break

    if bank_data is None:
        return {"error": f"Bank ${bank_num:02X} not found"}

    # Parse listing file
    listing_lines = []
    with open(listing_path, 'r', encoding='utf-8', errors='replace') as f:
        for line in f:
            parsed = parse_listing_line(line)
            if parsed:
                # Filter to address range if specified
                if start_addr and parsed.address < start_addr:
                    continue
                if end_addr and parsed.address >= end_addr:
                    continue
                listing_lines.append(parsed)

    # Create disassembler
    disasm = Disassembler()

    # Compare each listing line against disassembler output
    results = {
        "total_lines": len(listing_lines),
        "matched": 0,
        "byte_mismatch": 0,
        "mnemonic_mismatch": 0,
        "errors": []
    }

    for ll in listing_lines:
        offset = ll.address - base_address
        if offset < 0 or offset >= len(bank_data):
            results["errors"].append({
                "address": ll.address,
                "error": "Address outside bank range"
            })
            continue

        # Check if ROM bytes match listing bytes
        rom_bytes = bank_data[offset:offset+len(ll.bytes)]
        if rom_bytes != ll.bytes:
            results["byte_mismatch"] += 1
            results["errors"].append({
                "address": ll.address,
                "error": "Byte mismatch",
                "listing_bytes": ll.bytes.hex(),
                "rom_bytes": rom_bytes.hex()
            })
            continue

        # Disassemble the ROM at this address
        disasm_lines = disasm.disassemble_range(
            bank_data[offset:offset+len(ll.bytes)+4],
            ll.address
        )

        if not disasm_lines:
            results["errors"].append({
                "address": ll.address,
                "error": "Disassembler returned no output"
            })
            continue

        dl = disasm_lines[0]

        # Compare mnemonics (case-insensitive)
        if dl.mnemonic.upper() != ll.mnemonic.upper():
            # Some acceptable variations
            if ll.mnemonic in ['DC.B', 'DCB.B'] and dl.mnemonic in ['BRK', '???']:
                pass  # Data bytes
            else:
                results["mnemonic_mismatch"] += 1
                results["errors"].append({
                    "address": ll.address,
                    "error": "Mnemonic mismatch",
                    "listing_mnemonic": ll.mnemonic,
                    "disasm_mnemonic": dl.mnemonic,
                    "bytes": ll.bytes.hex()
                })
                continue

        results["matched"] += 1

    return results


def main():
    import argparse

    parser = argparse.ArgumentParser(description="Verify disassembler against listings")
    parser.add_argument("--rom", type=Path, required=True, help="ROM file")
    parser.add_argument("--listing", type=Path, required=True, help="Listing file")
    parser.add_argument("--bank", type=lambda x: int(x, 16), default=0xFF,
                        help="Bank number (hex)")
    parser.add_argument("--start", type=lambda x: int(x, 16), default=0,
                        help="Start address (hex)")
    parser.add_argument("--end", type=lambda x: int(x, 16), default=0,
                        help="End address (hex)")

    args = parser.parse_args()

    # Load ROM
    print(f"Loading ROM: {args.rom}")
    rom = RomFile.load(args.rom)
    print(f"  Type: {rom.rom_type.name if rom.rom_type else 'Unknown'}")
    print(f"  Size: {len(rom.data):,} bytes")

    # Verify
    print(f"\nVerifying bank ${args.bank:02X} against {args.listing}")
    results = verify_bank(rom, args.bank, args.listing, args.start, args.end)

    # Print results
    print(f"\n{'='*60}")
    print(f"Verification Results:")
    print(f"  Total lines: {results['total_lines']}")
    print(f"  Matched: {results['matched']}")
    print(f"  Byte mismatches: {results['byte_mismatch']}")
    print(f"  Mnemonic mismatches: {results['mnemonic_mismatch']}")

    if results["errors"]:
        print(f"\nFirst 20 errors:")
        for err in results["errors"][:20]:
            print(f"  ${err['address']:06X}: {err['error']}")
            for k, v in err.items():
                if k not in ['address', 'error']:
                    print(f"    {k}: {v}")


if __name__ == "__main__":
    main()
