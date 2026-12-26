#!/usr/bin/env python3
"""
Generate ROM 03 definition files from ROM 04 definitions.

Banks $FC and $FD are IDENTICAL between ROM 03 and ROM 04 (verified by MD5 fingerprints).
Banks $FE and $FF differ and require differential analysis.

This script:
1. Copies $FC and $FD definitions directly (high confidence)
2. Creates stub definitions for $FE and $FF (to be completed via analysis)
"""

import json
from pathlib import Path
from datetime import datetime


def load_json(path: Path) -> dict:
    """Load JSON file."""
    with open(path, 'r', encoding='utf-8') as f:
        return json.load(f)


def save_json(path: Path, data: dict):
    """Save JSON file with formatting."""
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
    print(f"  Created: {path.name}")


def create_rom03_bank_fc(rom04_fc: dict) -> dict:
    """
    Create ROM 03 Bank $FC definition.

    Bank $FC is IDENTICAL between ROM 03 and ROM 04.
    MD5 fingerprint: dbe41a805acef4f4 (verified)
    """
    rom03_fc = rom04_fc.copy()
    rom03_fc["bank_name"] = "System Managers (Bank $FC)"
    rom03_fc["description"] = "Apple IIGS ROM 03 Bank $FC - Memory Manager, SANE, Dialog, Font, Sound, ADB, and Scheduler. IDENTICAL to ROM 04."
    rom03_fc["generation_info"] = {
        "method": "direct_copy",
        "source": "rom04_bank_fc.json",
        "confidence": 1.0,
        "verified": True,
        "verification_method": "MD5 fingerprint match (dbe41a805acef4f4)",
        "generated_date": datetime.now().isoformat()[:10],
        "notes": "Bank $FC is byte-for-byte identical between ROM 03 and ROM 04"
    }
    return rom03_fc


def create_rom03_bank_fd(rom04_fd: dict) -> dict:
    """
    Create ROM 03 Bank $FD definition.

    Bank $FD is IDENTICAL between ROM 03 and ROM 04.
    MD5 fingerprint: 528356bdc123a63b (verified)
    """
    rom03_fd = rom04_fd.copy()
    rom03_fd["bank_name"] = "UI Managers (Bank $FD)"
    rom03_fd["description"] = "Apple IIGS ROM 03 Bank $FD - Window, Menu, Control Managers and Note Synthesizer. IDENTICAL to ROM 04."
    rom03_fd["generation_info"] = {
        "method": "direct_copy",
        "source": "rom04_bank_fd.json",
        "confidence": 1.0,
        "verified": True,
        "verification_method": "MD5 fingerprint match (528356bdc123a63b)",
        "generated_date": datetime.now().isoformat()[:10],
        "notes": "Bank $FD is byte-for-byte identical between ROM 03 and ROM 04"
    }
    return rom03_fd


def create_rom03_bank_fe(rom04_fe: dict) -> dict:
    """
    Create ROM 03 Bank $FE definition.

    Bank $FE is IDENTICAL between ROM 03 and ROM 04!
    MD5 fingerprint: bf5adc093be8562f (verified - same for both)
    """
    rom03_fe = rom04_fe.copy()
    rom03_fe["bank_name"] = "Toolbox Core (Bank $FE)"
    rom03_fe["description"] = "Apple IIGS ROM 03 Bank $FE - Tool Locator, QuickDraw, Event Manager, and core tools. IDENTICAL to ROM 04."
    rom03_fe["generation_info"] = {
        "method": "direct_copy",
        "source": "rom04_bank_fe.json",
        "confidence": 1.0,
        "verified": True,
        "verification_method": "MD5 fingerprint match (bf5adc093be8562f)",
        "generated_date": datetime.now().isoformat()[:10],
        "notes": "Bank $FE is byte-for-byte identical between ROM 03 and ROM 04"
    }
    return rom03_fe


def create_rom03_bank_ff_stub() -> dict:
    """
    Create ROM 03 Bank $FF stub definition.

    Bank $FF DIFFERS between ROM 03 and ROM 04.
    ROM 03 fingerprint: e39b6fb81cc9efab
    ROM 04 fingerprint: c75b0c6934d78b31
    """
    return {
        "bank_id": "FF",
        "bank_name": "Firmware (Bank $FF)",
        "description": "Apple IIGS ROM 03 Bank $FF - Firmware, Monitor, Serial, SmartPort, Applesoft",
        "address": "0xFF0000",
        "size_bytes": 65536,
        "components": [
            {
                "id": "SERIAL_DRIVER",
                "name": "Serial Driver",
                "address": "0xFF0000",
                "size": 4096,
                "color": "#9C27B0",
                "description": "Serial port driver (SCC Z8530)",
                "source_files": ["serial/serial.asm"]
            },
            {
                "id": "SMARTPORT",
                "name": "SmartPort",
                "address": "0xFF1000",
                "size": 8192,
                "color": "#FF5722",
                "description": "Block device protocol for disk drives",
                "source_files": ["smartport/smartport.asm"]
            },
            {
                "id": "APPLESOFT",
                "name": "Applesoft BASIC",
                "address": "0xFFD000",
                "size": 8192,
                "color": "#4CAF50",
                "description": "Applesoft BASIC interpreter",
                "source_files": ["applesoft/applesoft.asm"]
            },
            {
                "id": "MONITOR",
                "name": "Monitor",
                "address": "0xFFF000",
                "size": 3072,
                "color": "#607D8B",
                "description": "System monitor and boot code",
                "source_files": ["monitor/monitor.asm"]
            },
            {
                "id": "VECTORS",
                "name": "CPU Vectors",
                "address": "0xFFFFE0",
                "size": 32,
                "color": "#F44336",
                "description": "6502/65816 interrupt vectors",
                "region_type": "DATA_WORD"
            }
        ],
        "vectors": {
            "reset": "0xFA62",
            "irq": "0xFA40",
            "nmi": "0xFA43"
        },
        "generation_info": {
            "method": "stub_pending_analysis",
            "source": None,
            "confidence": 0.5,
            "verified": False,
            "verification_method": "Requires signature scanning and differential analysis",
            "generated_date": datetime.now().isoformat()[:10],
            "notes": "Stub file - component addresses likely differ from ROM 04. Firmware differs significantly between versions."
        }
    }


def main():
    """Generate ROM 03 definition files."""
    definitions_dir = Path(__file__).parent.parent / "resources" / "rom_definitions"

    print("Generating ROM 03 definition files...")
    print(f"Output directory: {definitions_dir}")
    print()

    # Load ROM 04 definitions
    rom04_fc = load_json(definitions_dir / "rom04_bank_fc.json")
    rom04_fd = load_json(definitions_dir / "rom04_bank_fd.json")
    rom04_fe = load_json(definitions_dir / "rom04_bank_fe.json")

    # Generate ROM 03 definitions
    print("Banks $FC, $FD, and $FE (IDENTICAL to ROM 04):")
    rom03_fc = create_rom03_bank_fc(rom04_fc)
    save_json(definitions_dir / "rom03_bank_fc.json", rom03_fc)

    rom03_fd = create_rom03_bank_fd(rom04_fd)
    save_json(definitions_dir / "rom03_bank_fd.json", rom03_fd)

    rom03_fe = create_rom03_bank_fe(rom04_fe)
    save_json(definitions_dir / "rom03_bank_fe.json", rom03_fe)

    print()
    print("Bank $FF (differs - stub created):")
    rom03_ff = create_rom03_bank_ff_stub()
    save_json(definitions_dir / "rom03_bank_ff.json", rom03_ff)

    print()
    print("Done! ROM 03 definition files created.")
    print()
    print("Coverage summary:")
    print("  Bank $FC: 100% (identical to ROM 04)")
    print("  Bank $FD: 100% (identical to ROM 04)")
    print("  Bank $FE: 100% (identical to ROM 04)")
    print("  Bank $FF: Stub (firmware differs - needs signature scanning)")


if __name__ == "__main__":
    main()
