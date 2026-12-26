#!/usr/bin/env python3
"""Verify disassembly across all available ROM versions."""

import sys
from pathlib import Path
from typing import Optional

sys.path.insert(0, str(Path(__file__).parent.parent / "src"))

from romiigs.core.rom_file import RomFile, RomType
from romiigs.core.disasm import Disassembler

# Known ROM locations (repo-relative fallback)
PROJECT_ROOT = Path(__file__).resolve().parents[2]
roms_dir = PROJECT_ROOT / "roms"
ROM_PATHS = sorted(str(p) for p in roms_dir.glob("*.bin")) if roms_dir.exists() else []


def analyze_rom(rom_path: Path) -> dict:
    """Analyze a ROM file and verify disassembly."""
    result = {
        "path": str(rom_path),
        "name": rom_path.name,
        "valid": False,
        "rom_type": None,
        "size": 0,
        "banks": [],
        "errors": [],
        "stats": {}
    }

    if not rom_path.exists():
        result["errors"].append(f"File not found: {rom_path}")
        return result

    try:
        rom = RomFile.load(rom_path)
        result["valid"] = True
        result["rom_type"] = rom.rom_type.name if rom.rom_type else "Unknown"
        result["size"] = len(rom.data)
        result["checksum"] = rom.checksum

        disasm = Disassembler()

        # Analyze each bank
        for bank_id, bank in sorted(rom.banks.items(), key=lambda x: x[0].value):
            bank_info = {
                "id": f"${bank_id.value:02X}",
                "base": f"${bank.address:06X}",
                "size": len(bank.data),
                "valid_opcodes": 0,
                "unknown_opcodes": 0,
                "total_instructions": 0
            }

            # Disassemble the entire bank
            try:
                lines = disasm.disassemble_range(bank.data, bank.address)
                bank_info["total_instructions"] = len(lines)

                for line in lines:
                    if line.mnemonic == "???":
                        bank_info["unknown_opcodes"] += 1
                    else:
                        bank_info["valid_opcodes"] += 1

            except Exception as e:
                result["errors"].append(f"Bank ${bank_id.value:02X}: {str(e)}")

            result["banks"].append(bank_info)

    except Exception as e:
        result["errors"].append(f"Load error: {str(e)}")

    return result


def verify_known_addresses(rom: RomFile, disasm: Disassembler) -> list:
    """Verify disassembly at known critical addresses."""
    errors = []

    # Known entry points and their expected instructions
    known_addresses = {
        # Bank FF - Firmware
        0xFF0000: ("JMP", "Serial BASIC entry"),
        0xFF0003: ("JMP", "Serial Pascal entry"),
        # Bank FC - Toolbox Dispatch
        0xFC0000: ("JSL", "Tool dispatch entry"),
        # Bank FE - Tool entry
        0xFE0000: None,  # Variable
    }

    for bank_id, bank in rom.banks.items():
        for addr, expected in known_addresses.items():
            if bank.address <= addr < bank.address + len(bank.data):
                offset = addr - bank.address
                lines = disasm.disassemble_range(bank.data[offset:offset+8], addr)

                if expected and lines:
                    exp_mnem, desc = expected
                    if lines[0].mnemonic.upper() != exp_mnem.upper():
                        errors.append({
                            "address": f"${addr:06X}",
                            "expected": exp_mnem,
                            "actual": lines[0].mnemonic,
                            "description": desc
                        })

    return errors


def main():
    print("ROM Verification Suite")
    print("=" * 70)
    print()

    total_errors = 0
    total_unknown = 0
    total_valid = 0

    for rom_path in ROM_PATHS:
        path = Path(rom_path)
        print(f"Analyzing: {path.name}")
        print("-" * 70)

        result = analyze_rom(path)

        if not result["valid"]:
            print(f"  ERROR: {result['errors']}")
            print()
            continue

        print(f"  Type: {result['rom_type']}")
        print(f"  Size: {result['size']:,} bytes")
        print(f"  Checksum: {result.get('checksum', 'N/A')}")
        print()

        print("  Banks:")
        for bank in result["banks"]:
            pct = (bank["valid_opcodes"] / bank["total_instructions"] * 100
                   if bank["total_instructions"] > 0 else 0)
            print(f"    {bank['id']}: {bank['total_instructions']:,} instructions, "
                  f"{bank['valid_opcodes']:,} valid ({pct:.1f}%), "
                  f"{bank['unknown_opcodes']:,} unknown")

            total_valid += bank["valid_opcodes"]
            total_unknown += bank["unknown_opcodes"]

        if result["errors"]:
            print(f"\n  Errors:")
            for err in result["errors"]:
                print(f"    {err}")
            total_errors += len(result["errors"])

        print()

    print("=" * 70)
    print(f"Summary:")
    print(f"  Total valid instructions: {total_valid:,}")
    print(f"  Total unknown opcodes: {total_unknown:,}")
    print(f"  Total errors: {total_errors}")

    if total_unknown > 0:
        print(f"\nNote: Unknown opcodes may be data bytes misinterpreted as code")

    return total_errors == 0


if __name__ == "__main__":
    success = main()
    sys.exit(0 if success else 1)
