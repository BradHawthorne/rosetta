"""Disassemble Serial driver from ROM4 for documentation verification."""

import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PROJECT_ROOT / "romiigs" / "src"))

from romiigs.core.disasm import Disassembler
from romiigs.core.rom_file import RomFile, BankId

# Load ROM4
rom = RomFile.load(PROJECT_ROOT / "romiigs" / "test_data" / "rom4" / "ROM4_combined.bin")
bank_ff = rom.banks[BankId.FF]

# Disassemble Serial driver (first 4KB)
disasm = Disassembler()

# Add known entry point symbols
disasm.set_symbol(0xFF0000, 'BASIC_ENTRY')
disasm.set_symbol(0xFF0003, 'PASCAL_ENTRY')
disasm.set_symbol(0xFF0006, 'EXT_ENTRY')
disasm.set_symbol(0xFF0009, 'ATDEQ_ENTRY')
disasm.set_symbol(0xFF000C, 'MAIN_DISPATCH')

# Disassemble first portion of Serial driver
serial_data = bank_ff.data[:0x300]  # First 768 bytes
lines = disasm.disassemble_range(serial_data, 0xFF0000)

print('# Serial Driver Disassembly Verification')
print('# ROM4 - First 768 bytes')
print()

for line in lines:
    bytes_str = ' '.join(f'{b:02X}' for b in line.bytes)

    # Format output
    if line.label:
        print(f'\n{line.label}:')

    instr = f'{line.mnemonic:<4} {line.operand}'
    comment = ''
    if line.branch_target:
        comment = f'; -> ${line.branch_target:04X}'

    print(f'${line.address:06X}  {bytes_str:<12}  {instr:<20} {comment}')
