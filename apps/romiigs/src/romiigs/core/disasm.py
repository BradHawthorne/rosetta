"""65816 disassembler for Apple IIGS ROM analysis.

This module provides 65816 disassembly capabilities that will eventually
be shared with the full Rosetta toolchain.
"""

import re
from dataclasses import dataclass
from enum import Enum, auto
from typing import Optional

from .hw_registers import get_register, get_register_name
from .toolbox_reference import decode_tool_call


class AddressMode(Enum):
    """65816 addressing modes."""
    IMPLIED = auto()           # CLC
    ACCUMULATOR = auto()       # ASL A
    IMMEDIATE_8 = auto()       # LDA #$12
    IMMEDIATE_16 = auto()      # LDA #$1234
    IMMEDIATE_M = auto()       # LDA # (size depends on M flag)
    IMMEDIATE_X = auto()       # LDX # (size depends on X flag)
    DIRECT = auto()            # LDA $12
    DIRECT_X = auto()          # LDA $12,X
    DIRECT_Y = auto()          # LDA $12,Y
    DIRECT_INDIRECT = auto()   # LDA ($12)
    DIRECT_X_INDIRECT = auto() # LDA ($12,X)
    DIRECT_INDIRECT_Y = auto() # LDA ($12),Y
    DIRECT_INDIRECT_LONG = auto()      # LDA [$12]
    DIRECT_INDIRECT_LONG_Y = auto()    # LDA [$12],Y
    ABSOLUTE = auto()          # LDA $1234
    ABSOLUTE_X = auto()        # LDA $1234,X
    ABSOLUTE_Y = auto()        # LDA $1234,Y
    ABSOLUTE_INDIRECT = auto() # JMP ($1234)
    ABSOLUTE_X_INDIRECT = auto()       # JMP ($1234,X)
    ABSOLUTE_LONG = auto()     # LDA $123456
    ABSOLUTE_LONG_X = auto()   # LDA $123456,X
    ABSOLUTE_INDIRECT_LONG = auto()    # JML [$1234]
    RELATIVE_8 = auto()        # BRA $xx
    RELATIVE_16 = auto()       # BRL $xxxx
    STACK_RELATIVE = auto()    # LDA $12,S
    STACK_RELATIVE_INDIRECT_Y = auto() # LDA ($12,S),Y
    BLOCK_MOVE = auto()        # MVN/MVP $12,$34


@dataclass
class Opcode:
    """Definition of a 65816 opcode."""
    mnemonic: str
    mode: AddressMode
    cycles: int = 0
    flags_affected: str = ""


# 65816 opcode table (all 256 opcodes)
OPCODES: dict[int, Opcode] = {
    # 0x00-0x0F
    0x00: Opcode("BRK", AddressMode.IMMEDIATE_8, 7),
    0x01: Opcode("ORA", AddressMode.DIRECT_X_INDIRECT, 6),
    0x02: Opcode("COP", AddressMode.IMMEDIATE_8, 7),
    0x03: Opcode("ORA", AddressMode.STACK_RELATIVE, 4),
    0x04: Opcode("TSB", AddressMode.DIRECT, 5),
    0x05: Opcode("ORA", AddressMode.DIRECT, 3),
    0x06: Opcode("ASL", AddressMode.DIRECT, 5),
    0x07: Opcode("ORA", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0x08: Opcode("PHP", AddressMode.IMPLIED, 3),
    0x09: Opcode("ORA", AddressMode.IMMEDIATE_M, 2),
    0x0A: Opcode("ASL", AddressMode.ACCUMULATOR, 2),
    0x0B: Opcode("PHD", AddressMode.IMPLIED, 4),
    0x0C: Opcode("TSB", AddressMode.ABSOLUTE, 6),
    0x0D: Opcode("ORA", AddressMode.ABSOLUTE, 4),
    0x0E: Opcode("ASL", AddressMode.ABSOLUTE, 6),
    0x0F: Opcode("ORA", AddressMode.ABSOLUTE_LONG, 5),

    # 0x10-0x1F
    0x10: Opcode("BPL", AddressMode.RELATIVE_8, 2),
    0x11: Opcode("ORA", AddressMode.DIRECT_INDIRECT_Y, 5),
    0x12: Opcode("ORA", AddressMode.DIRECT_INDIRECT, 5),
    0x13: Opcode("ORA", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0x14: Opcode("TRB", AddressMode.DIRECT, 5),
    0x15: Opcode("ORA", AddressMode.DIRECT_X, 4),
    0x16: Opcode("ASL", AddressMode.DIRECT_X, 6),
    0x17: Opcode("ORA", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0x18: Opcode("CLC", AddressMode.IMPLIED, 2),
    0x19: Opcode("ORA", AddressMode.ABSOLUTE_Y, 4),
    0x1A: Opcode("INC", AddressMode.ACCUMULATOR, 2),
    0x1B: Opcode("TCS", AddressMode.IMPLIED, 2),
    0x1C: Opcode("TRB", AddressMode.ABSOLUTE, 6),
    0x1D: Opcode("ORA", AddressMode.ABSOLUTE_X, 4),
    0x1E: Opcode("ASL", AddressMode.ABSOLUTE_X, 7),
    0x1F: Opcode("ORA", AddressMode.ABSOLUTE_LONG_X, 5),

    # 0x20-0x2F
    0x20: Opcode("JSR", AddressMode.ABSOLUTE, 6),
    0x21: Opcode("AND", AddressMode.DIRECT_X_INDIRECT, 6),
    0x22: Opcode("JSL", AddressMode.ABSOLUTE_LONG, 8),
    0x23: Opcode("AND", AddressMode.STACK_RELATIVE, 4),
    0x24: Opcode("BIT", AddressMode.DIRECT, 3),
    0x25: Opcode("AND", AddressMode.DIRECT, 3),
    0x26: Opcode("ROL", AddressMode.DIRECT, 5),
    0x27: Opcode("AND", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0x28: Opcode("PLP", AddressMode.IMPLIED, 4),
    0x29: Opcode("AND", AddressMode.IMMEDIATE_M, 2),
    0x2A: Opcode("ROL", AddressMode.ACCUMULATOR, 2),
    0x2B: Opcode("PLD", AddressMode.IMPLIED, 5),
    0x2C: Opcode("BIT", AddressMode.ABSOLUTE, 4),
    0x2D: Opcode("AND", AddressMode.ABSOLUTE, 4),
    0x2E: Opcode("ROL", AddressMode.ABSOLUTE, 6),
    0x2F: Opcode("AND", AddressMode.ABSOLUTE_LONG, 5),

    # 0x30-0x3F
    0x30: Opcode("BMI", AddressMode.RELATIVE_8, 2),
    0x31: Opcode("AND", AddressMode.DIRECT_INDIRECT_Y, 5),
    0x32: Opcode("AND", AddressMode.DIRECT_INDIRECT, 5),
    0x33: Opcode("AND", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0x34: Opcode("BIT", AddressMode.DIRECT_X, 4),
    0x35: Opcode("AND", AddressMode.DIRECT_X, 4),
    0x36: Opcode("ROL", AddressMode.DIRECT_X, 6),
    0x37: Opcode("AND", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0x38: Opcode("SEC", AddressMode.IMPLIED, 2),
    0x39: Opcode("AND", AddressMode.ABSOLUTE_Y, 4),
    0x3A: Opcode("DEC", AddressMode.ACCUMULATOR, 2),
    0x3B: Opcode("TSC", AddressMode.IMPLIED, 2),
    0x3C: Opcode("BIT", AddressMode.ABSOLUTE_X, 4),
    0x3D: Opcode("AND", AddressMode.ABSOLUTE_X, 4),
    0x3E: Opcode("ROL", AddressMode.ABSOLUTE_X, 7),
    0x3F: Opcode("AND", AddressMode.ABSOLUTE_LONG_X, 5),

    # 0x40-0x4F
    0x40: Opcode("RTI", AddressMode.IMPLIED, 6),
    0x41: Opcode("EOR", AddressMode.DIRECT_X_INDIRECT, 6),
    0x42: Opcode("WDM", AddressMode.IMMEDIATE_8, 2),  # Reserved
    0x43: Opcode("EOR", AddressMode.STACK_RELATIVE, 4),
    0x44: Opcode("MVP", AddressMode.BLOCK_MOVE, 7),
    0x45: Opcode("EOR", AddressMode.DIRECT, 3),
    0x46: Opcode("LSR", AddressMode.DIRECT, 5),
    0x47: Opcode("EOR", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0x48: Opcode("PHA", AddressMode.IMPLIED, 3),
    0x49: Opcode("EOR", AddressMode.IMMEDIATE_M, 2),
    0x4A: Opcode("LSR", AddressMode.ACCUMULATOR, 2),
    0x4B: Opcode("PHK", AddressMode.IMPLIED, 3),
    0x4C: Opcode("JMP", AddressMode.ABSOLUTE, 3),
    0x4D: Opcode("EOR", AddressMode.ABSOLUTE, 4),
    0x4E: Opcode("LSR", AddressMode.ABSOLUTE, 6),
    0x4F: Opcode("EOR", AddressMode.ABSOLUTE_LONG, 5),

    # 0x50-0x5F
    0x50: Opcode("BVC", AddressMode.RELATIVE_8, 2),
    0x51: Opcode("EOR", AddressMode.DIRECT_INDIRECT_Y, 5),
    0x52: Opcode("EOR", AddressMode.DIRECT_INDIRECT, 5),
    0x53: Opcode("EOR", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0x54: Opcode("MVN", AddressMode.BLOCK_MOVE, 7),
    0x55: Opcode("EOR", AddressMode.DIRECT_X, 4),
    0x56: Opcode("LSR", AddressMode.DIRECT_X, 6),
    0x57: Opcode("EOR", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0x58: Opcode("CLI", AddressMode.IMPLIED, 2),
    0x59: Opcode("EOR", AddressMode.ABSOLUTE_Y, 4),
    0x5A: Opcode("PHY", AddressMode.IMPLIED, 3),
    0x5B: Opcode("TCD", AddressMode.IMPLIED, 2),
    0x5C: Opcode("JML", AddressMode.ABSOLUTE_LONG, 4),
    0x5D: Opcode("EOR", AddressMode.ABSOLUTE_X, 4),
    0x5E: Opcode("LSR", AddressMode.ABSOLUTE_X, 7),
    0x5F: Opcode("EOR", AddressMode.ABSOLUTE_LONG_X, 5),

    # 0x60-0x6F
    0x60: Opcode("RTS", AddressMode.IMPLIED, 6),
    0x61: Opcode("ADC", AddressMode.DIRECT_X_INDIRECT, 6),
    0x62: Opcode("PER", AddressMode.RELATIVE_16, 6),
    0x63: Opcode("ADC", AddressMode.STACK_RELATIVE, 4),
    0x64: Opcode("STZ", AddressMode.DIRECT, 3),
    0x65: Opcode("ADC", AddressMode.DIRECT, 3),
    0x66: Opcode("ROR", AddressMode.DIRECT, 5),
    0x67: Opcode("ADC", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0x68: Opcode("PLA", AddressMode.IMPLIED, 4),
    0x69: Opcode("ADC", AddressMode.IMMEDIATE_M, 2),
    0x6A: Opcode("ROR", AddressMode.ACCUMULATOR, 2),
    0x6B: Opcode("RTL", AddressMode.IMPLIED, 6),
    0x6C: Opcode("JMP", AddressMode.ABSOLUTE_INDIRECT, 5),
    0x6D: Opcode("ADC", AddressMode.ABSOLUTE, 4),
    0x6E: Opcode("ROR", AddressMode.ABSOLUTE, 6),
    0x6F: Opcode("ADC", AddressMode.ABSOLUTE_LONG, 5),

    # 0x70-0x7F
    0x70: Opcode("BVS", AddressMode.RELATIVE_8, 2),
    0x71: Opcode("ADC", AddressMode.DIRECT_INDIRECT_Y, 5),
    0x72: Opcode("ADC", AddressMode.DIRECT_INDIRECT, 5),
    0x73: Opcode("ADC", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0x74: Opcode("STZ", AddressMode.DIRECT_X, 4),
    0x75: Opcode("ADC", AddressMode.DIRECT_X, 4),
    0x76: Opcode("ROR", AddressMode.DIRECT_X, 6),
    0x77: Opcode("ADC", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0x78: Opcode("SEI", AddressMode.IMPLIED, 2),
    0x79: Opcode("ADC", AddressMode.ABSOLUTE_Y, 4),
    0x7A: Opcode("PLY", AddressMode.IMPLIED, 4),
    0x7B: Opcode("TDC", AddressMode.IMPLIED, 2),
    0x7C: Opcode("JMP", AddressMode.ABSOLUTE_X_INDIRECT, 6),
    0x7D: Opcode("ADC", AddressMode.ABSOLUTE_X, 4),
    0x7E: Opcode("ROR", AddressMode.ABSOLUTE_X, 7),
    0x7F: Opcode("ADC", AddressMode.ABSOLUTE_LONG_X, 5),

    # 0x80-0x8F
    0x80: Opcode("BRA", AddressMode.RELATIVE_8, 3),
    0x81: Opcode("STA", AddressMode.DIRECT_X_INDIRECT, 6),
    0x82: Opcode("BRL", AddressMode.RELATIVE_16, 4),
    0x83: Opcode("STA", AddressMode.STACK_RELATIVE, 4),
    0x84: Opcode("STY", AddressMode.DIRECT, 3),
    0x85: Opcode("STA", AddressMode.DIRECT, 3),
    0x86: Opcode("STX", AddressMode.DIRECT, 3),
    0x87: Opcode("STA", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0x88: Opcode("DEY", AddressMode.IMPLIED, 2),
    0x89: Opcode("BIT", AddressMode.IMMEDIATE_M, 2),
    0x8A: Opcode("TXA", AddressMode.IMPLIED, 2),
    0x8B: Opcode("PHB", AddressMode.IMPLIED, 3),
    0x8C: Opcode("STY", AddressMode.ABSOLUTE, 4),
    0x8D: Opcode("STA", AddressMode.ABSOLUTE, 4),
    0x8E: Opcode("STX", AddressMode.ABSOLUTE, 4),
    0x8F: Opcode("STA", AddressMode.ABSOLUTE_LONG, 5),

    # 0x90-0x9F
    0x90: Opcode("BCC", AddressMode.RELATIVE_8, 2),
    0x91: Opcode("STA", AddressMode.DIRECT_INDIRECT_Y, 6),
    0x92: Opcode("STA", AddressMode.DIRECT_INDIRECT, 5),
    0x93: Opcode("STA", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0x94: Opcode("STY", AddressMode.DIRECT_X, 4),
    0x95: Opcode("STA", AddressMode.DIRECT_X, 4),
    0x96: Opcode("STX", AddressMode.DIRECT_Y, 4),
    0x97: Opcode("STA", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0x98: Opcode("TYA", AddressMode.IMPLIED, 2),
    0x99: Opcode("STA", AddressMode.ABSOLUTE_Y, 5),
    0x9A: Opcode("TXS", AddressMode.IMPLIED, 2),
    0x9B: Opcode("TXY", AddressMode.IMPLIED, 2),
    0x9C: Opcode("STZ", AddressMode.ABSOLUTE, 4),
    0x9D: Opcode("STA", AddressMode.ABSOLUTE_X, 5),
    0x9E: Opcode("STZ", AddressMode.ABSOLUTE_X, 5),
    0x9F: Opcode("STA", AddressMode.ABSOLUTE_LONG_X, 5),

    # 0xA0-0xAF
    0xA0: Opcode("LDY", AddressMode.IMMEDIATE_X, 2),
    0xA1: Opcode("LDA", AddressMode.DIRECT_X_INDIRECT, 6),
    0xA2: Opcode("LDX", AddressMode.IMMEDIATE_X, 2),
    0xA3: Opcode("LDA", AddressMode.STACK_RELATIVE, 4),
    0xA4: Opcode("LDY", AddressMode.DIRECT, 3),
    0xA5: Opcode("LDA", AddressMode.DIRECT, 3),
    0xA6: Opcode("LDX", AddressMode.DIRECT, 3),
    0xA7: Opcode("LDA", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0xA8: Opcode("TAY", AddressMode.IMPLIED, 2),
    0xA9: Opcode("LDA", AddressMode.IMMEDIATE_M, 2),
    0xAA: Opcode("TAX", AddressMode.IMPLIED, 2),
    0xAB: Opcode("PLB", AddressMode.IMPLIED, 4),
    0xAC: Opcode("LDY", AddressMode.ABSOLUTE, 4),
    0xAD: Opcode("LDA", AddressMode.ABSOLUTE, 4),
    0xAE: Opcode("LDX", AddressMode.ABSOLUTE, 4),
    0xAF: Opcode("LDA", AddressMode.ABSOLUTE_LONG, 5),

    # 0xB0-0xBF
    0xB0: Opcode("BCS", AddressMode.RELATIVE_8, 2),
    0xB1: Opcode("LDA", AddressMode.DIRECT_INDIRECT_Y, 5),
    0xB2: Opcode("LDA", AddressMode.DIRECT_INDIRECT, 5),
    0xB3: Opcode("LDA", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0xB4: Opcode("LDY", AddressMode.DIRECT_X, 4),
    0xB5: Opcode("LDA", AddressMode.DIRECT_X, 4),
    0xB6: Opcode("LDX", AddressMode.DIRECT_Y, 4),
    0xB7: Opcode("LDA", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0xB8: Opcode("CLV", AddressMode.IMPLIED, 2),
    0xB9: Opcode("LDA", AddressMode.ABSOLUTE_Y, 4),
    0xBA: Opcode("TSX", AddressMode.IMPLIED, 2),
    0xBB: Opcode("TYX", AddressMode.IMPLIED, 2),
    0xBC: Opcode("LDY", AddressMode.ABSOLUTE_X, 4),
    0xBD: Opcode("LDA", AddressMode.ABSOLUTE_X, 4),
    0xBE: Opcode("LDX", AddressMode.ABSOLUTE_Y, 4),
    0xBF: Opcode("LDA", AddressMode.ABSOLUTE_LONG_X, 5),

    # 0xC0-0xCF
    0xC0: Opcode("CPY", AddressMode.IMMEDIATE_X, 2),
    0xC1: Opcode("CMP", AddressMode.DIRECT_X_INDIRECT, 6),
    0xC2: Opcode("REP", AddressMode.IMMEDIATE_8, 3),
    0xC3: Opcode("CMP", AddressMode.STACK_RELATIVE, 4),
    0xC4: Opcode("CPY", AddressMode.DIRECT, 3),
    0xC5: Opcode("CMP", AddressMode.DIRECT, 3),
    0xC6: Opcode("DEC", AddressMode.DIRECT, 5),
    0xC7: Opcode("CMP", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0xC8: Opcode("INY", AddressMode.IMPLIED, 2),
    0xC9: Opcode("CMP", AddressMode.IMMEDIATE_M, 2),
    0xCA: Opcode("DEX", AddressMode.IMPLIED, 2),
    0xCB: Opcode("WAI", AddressMode.IMPLIED, 3),
    0xCC: Opcode("CPY", AddressMode.ABSOLUTE, 4),
    0xCD: Opcode("CMP", AddressMode.ABSOLUTE, 4),
    0xCE: Opcode("DEC", AddressMode.ABSOLUTE, 6),
    0xCF: Opcode("CMP", AddressMode.ABSOLUTE_LONG, 5),

    # 0xD0-0xDF
    0xD0: Opcode("BNE", AddressMode.RELATIVE_8, 2),
    0xD1: Opcode("CMP", AddressMode.DIRECT_INDIRECT_Y, 5),
    0xD2: Opcode("CMP", AddressMode.DIRECT_INDIRECT, 5),
    0xD3: Opcode("CMP", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0xD4: Opcode("PEI", AddressMode.DIRECT, 6),
    0xD5: Opcode("CMP", AddressMode.DIRECT_X, 4),
    0xD6: Opcode("DEC", AddressMode.DIRECT_X, 6),
    0xD7: Opcode("CMP", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0xD8: Opcode("CLD", AddressMode.IMPLIED, 2),
    0xD9: Opcode("CMP", AddressMode.ABSOLUTE_Y, 4),
    0xDA: Opcode("PHX", AddressMode.IMPLIED, 3),
    0xDB: Opcode("STP", AddressMode.IMPLIED, 3),
    0xDC: Opcode("JML", AddressMode.ABSOLUTE_INDIRECT_LONG, 6),
    0xDD: Opcode("CMP", AddressMode.ABSOLUTE_X, 4),
    0xDE: Opcode("DEC", AddressMode.ABSOLUTE_X, 7),
    0xDF: Opcode("CMP", AddressMode.ABSOLUTE_LONG_X, 5),

    # 0xE0-0xEF
    0xE0: Opcode("CPX", AddressMode.IMMEDIATE_X, 2),
    0xE1: Opcode("SBC", AddressMode.DIRECT_X_INDIRECT, 6),
    0xE2: Opcode("SEP", AddressMode.IMMEDIATE_8, 3),
    0xE3: Opcode("SBC", AddressMode.STACK_RELATIVE, 4),
    0xE4: Opcode("CPX", AddressMode.DIRECT, 3),
    0xE5: Opcode("SBC", AddressMode.DIRECT, 3),
    0xE6: Opcode("INC", AddressMode.DIRECT, 5),
    0xE7: Opcode("SBC", AddressMode.DIRECT_INDIRECT_LONG, 6),
    0xE8: Opcode("INX", AddressMode.IMPLIED, 2),
    0xE9: Opcode("SBC", AddressMode.IMMEDIATE_M, 2),
    0xEA: Opcode("NOP", AddressMode.IMPLIED, 2),
    0xEB: Opcode("XBA", AddressMode.IMPLIED, 3),
    0xEC: Opcode("CPX", AddressMode.ABSOLUTE, 4),
    0xED: Opcode("SBC", AddressMode.ABSOLUTE, 4),
    0xEE: Opcode("INC", AddressMode.ABSOLUTE, 6),
    0xEF: Opcode("SBC", AddressMode.ABSOLUTE_LONG, 5),

    # 0xF0-0xFF
    0xF0: Opcode("BEQ", AddressMode.RELATIVE_8, 2),
    0xF1: Opcode("SBC", AddressMode.DIRECT_INDIRECT_Y, 5),
    0xF2: Opcode("SBC", AddressMode.DIRECT_INDIRECT, 5),
    0xF3: Opcode("SBC", AddressMode.STACK_RELATIVE_INDIRECT_Y, 7),
    0xF4: Opcode("PEA", AddressMode.ABSOLUTE, 5),
    0xF5: Opcode("SBC", AddressMode.DIRECT_X, 4),
    0xF6: Opcode("INC", AddressMode.DIRECT_X, 6),
    0xF7: Opcode("SBC", AddressMode.DIRECT_INDIRECT_LONG_Y, 6),
    0xF8: Opcode("SED", AddressMode.IMPLIED, 2),
    0xF9: Opcode("SBC", AddressMode.ABSOLUTE_Y, 4),
    0xFA: Opcode("PLX", AddressMode.IMPLIED, 4),
    0xFB: Opcode("XCE", AddressMode.IMPLIED, 2),
    0xFC: Opcode("JSR", AddressMode.ABSOLUTE_X_INDIRECT, 8),
    0xFD: Opcode("SBC", AddressMode.ABSOLUTE_X, 4),
    0xFE: Opcode("INC", AddressMode.ABSOLUTE_X, 7),
    0xFF: Opcode("SBC", AddressMode.ABSOLUTE_LONG_X, 5),
}


def get_operand_size(mode: AddressMode, m_flag: bool = True, x_flag: bool = True) -> int:
    """Get the operand size in bytes for an addressing mode.

    Args:
        mode: The addressing mode
        m_flag: True if accumulator is 8-bit (M=1)
        x_flag: True if index registers are 8-bit (X=1)

    Returns:
        Number of operand bytes (0-3)
    """
    sizes = {
        AddressMode.IMPLIED: 0,
        AddressMode.ACCUMULATOR: 0,
        AddressMode.IMMEDIATE_8: 1,
        AddressMode.IMMEDIATE_16: 2,
        AddressMode.DIRECT: 1,
        AddressMode.DIRECT_X: 1,
        AddressMode.DIRECT_Y: 1,
        AddressMode.DIRECT_INDIRECT: 1,
        AddressMode.DIRECT_X_INDIRECT: 1,
        AddressMode.DIRECT_INDIRECT_Y: 1,
        AddressMode.DIRECT_INDIRECT_LONG: 1,
        AddressMode.DIRECT_INDIRECT_LONG_Y: 1,
        AddressMode.ABSOLUTE: 2,
        AddressMode.ABSOLUTE_X: 2,
        AddressMode.ABSOLUTE_Y: 2,
        AddressMode.ABSOLUTE_INDIRECT: 2,
        AddressMode.ABSOLUTE_X_INDIRECT: 2,
        AddressMode.ABSOLUTE_LONG: 3,
        AddressMode.ABSOLUTE_LONG_X: 3,
        AddressMode.ABSOLUTE_INDIRECT_LONG: 2,
        AddressMode.RELATIVE_8: 1,
        AddressMode.RELATIVE_16: 2,
        AddressMode.STACK_RELATIVE: 1,
        AddressMode.STACK_RELATIVE_INDIRECT_Y: 1,
        AddressMode.BLOCK_MOVE: 2,
    }

    if mode == AddressMode.IMMEDIATE_M:
        return 1 if m_flag else 2
    elif mode == AddressMode.IMMEDIATE_X:
        return 1 if x_flag else 2

    return sizes.get(mode, 0)


@dataclass
class DisasmLine:
    """A single line of disassembly."""
    address: int
    bytes: bytes
    mnemonic: str
    operand: str
    comment: str = ""
    label: str = ""
    is_branch_target: bool = False
    branch_target: Optional[int] = None  # Target address for branches/jumps
    is_data: bool = False          # True if this is a data directive, not an instruction
    data_directive: str = ""       # "DC.B", "DC.W", "DC.L", "DS.B", "DC.S"
    comment_source: str = ""       # "ai", "listing", "user", "annotation", ""


class Disassembler:
    """65816 disassembler with processor state tracking."""

    def __init__(self, auto_io_comments: bool = True):
        """Initialize the disassembler.

        Args:
            auto_io_comments: If True, automatically add comments for I/O
                register accesses (e.g., "CYAREG" for $C036).
        """
        self.m_flag: bool = True   # Accumulator 8-bit
        self.x_flag: bool = True   # Index registers 8-bit
        self.e_flag: bool = True   # Emulation mode
        self.symbols: dict[int, str] = {}  # Address -> symbol name
        self.comments: dict[int, str] = {}  # Address -> comment
        self.comment_sources: dict[int, str] = {}  # Address -> source tag
        self.section_headers: dict[int, str] = {}  # Address -> section header text
        self.file_headers: dict[int, str] = {}  # Address -> file header text (component/file name)
        self.branch_targets: set[int] = set()
        self._region_map = None  # Optional RegionMap for data-aware disassembly
        self.auto_io_comments = auto_io_comments
        self._last_ldx_value: Optional[int] = None  # Track LDX # for toolbox calls
        self._instr_history: list[str] = []  # Recent instruction mnemonics for pattern detection
        self._pattern_comments: dict[int, str] = {}  # Deferred pattern comments by address
        self._last_was_toolbox_call: bool = False  # Track toolbox calls for error handling
        self._push_count: int = 0  # Track consecutive pushes for toolbox parameters
        # Register value tracking for context
        self._reg_a: Optional[int] = None  # Last known value in A
        self._reg_x: Optional[int] = None  # Last known value in X
        self._reg_y: Optional[int] = None  # Last known value in Y
        self._last_dp: Optional[int] = None  # Last known direct page base

    def set_region_map(self, region_map):
        """Set a RegionMap for region-aware disassembly.

        When set, disassemble_range() will emit data directives
        (DC.B, DC.W, DC.L, DS.B, DC.S) for non-code regions
        instead of attempting instruction disassembly.
        """
        self._region_map = region_map

    def set_symbol(self, address: int, name: str):
        """Add a symbol at an address."""
        self.symbols[address] = name

    def set_comment(self, address: int, comment: str, source: str = ""):
        """Add a comment at an address.

        Args:
            address: The address to annotate.
            comment: The comment text.
            source: Optional source tag ("ai", "listing", "user", "annotation").
        """
        self.comments[address] = comment
        if source:
            self.comment_sources[address] = source

    def set_section_header(self, address: int, header: str):
        """Add a section header at an address.

        Section headers are displayed as dividers above the code,
        visually separating logical code sections.

        Args:
            address: The address where the section starts.
            header: The section header text (e.g., "INITIALIZATION").
        """
        self.section_headers[address] = header

    def get_section_header(self, address: int) -> str:
        """Get section header at an address, if any."""
        return self.section_headers.get(address, "")

    def set_file_header(self, address: int, header: str):
        """Add a file/component header at an address.

        File headers are displayed as prominent dividers indicating
        the start of a new source file or component in the ROM.

        Args:
            address: The address where the file/component starts.
            header: The file header text (e.g., "Sound Manager", "MIDI.asm").
        """
        self.file_headers[address] = header

    def get_file_header(self, address: int) -> str:
        """Get file header at an address, if any."""
        return self.file_headers.get(address, "")

    def load_symbols_from_listing(self, listing_path: str,
                                   base_address: int = 0,
                                   include_equates: bool = False):
        """Load symbols from an assembly listing file.

        Parses .lst files from AsmIIgs v2.0.0 or MPW IIGS Assembler v1.2
        and populates self.symbols and self.comments dictionaries.

        Args:
            listing_path: Path to the .lst file.
            base_address: Base address offset to add to all listing addresses.
                For ROM components, this maps the listing's ORG-relative
                addresses to absolute ROM addresses (e.g., $FF0000 for
                Bank $FF components).
            include_equates: If True, also add equate values to the
                symbols dictionary.
        """
        from .lst_parser import parse_listing_file

        result = parse_listing_file(listing_path)

        # Add code labels (address -> name)
        for address, name in result.symbols.items():
            self.symbols[address + base_address] = name

        # Add comments (address -> comment text)
        for address, comment in result.comments.items():
            self.comments[address + base_address] = comment

        # Optionally add equates as symbols at their absolute values
        if include_equates:
            for name, value in result.equates.items():
                if value not in self.symbols:
                    self.symbols[value] = name

    def disassemble_instruction(self, data: bytes, address: int) -> DisasmLine:
        """Disassemble a single instruction.

        Args:
            data: Byte data starting at the instruction
            address: Address of the instruction

        Returns:
            DisasmLine with disassembly info
        """
        if not data:
            return DisasmLine(address, b"", "???", "", "No data")

        opcode_byte = data[0]
        opcode = OPCODES.get(opcode_byte)

        if not opcode:
            return DisasmLine(address, bytes([opcode_byte]), "???", f"${opcode_byte:02X}", "Unknown opcode")

        # Get operand size
        operand_size = get_operand_size(opcode.mode, self.m_flag, self.x_flag)
        total_size = 1 + operand_size

        if len(data) < total_size:
            return DisasmLine(address, data[:len(data)], "???", "", "Incomplete instruction")

        instr_bytes = bytes(data[:total_size])
        operand_bytes = data[1:total_size]

        # Format operand
        operand_str, branch_target = self._format_operand(opcode, operand_bytes, address)

        # Track REP/SEP for flag changes
        self._update_flags(opcode_byte, operand_bytes)

        # Get symbol/comment
        label = self.symbols.get(address, "")
        comment = self.comments.get(address, "")
        comment_source = self.comment_sources.get(address, "")

        # Auto-generate I/O register comments if enabled and no comment exists
        if self.auto_io_comments and not comment:
            io_comment = self._get_io_register_comment(operand_str)
            if io_comment:
                comment = io_comment
                comment_source = "auto_io"

        # Track LDX immediate values for toolbox call detection
        if opcode.mnemonic == "LDX" and opcode.mode in (AddressMode.IMMEDIATE_X, AddressMode.IMMEDIATE_16):
            if len(operand_bytes) >= 2:
                self._last_ldx_value = operand_bytes[0] | (operand_bytes[1] << 8)
                self._reg_x = self._last_ldx_value
            elif len(operand_bytes) == 1:
                self._last_ldx_value = operand_bytes[0]
                self._reg_x = self._last_ldx_value

        # Track register values for all immediate loads
        if opcode.mode in (AddressMode.IMMEDIATE_8, AddressMode.IMMEDIATE_16,
                           AddressMode.IMMEDIATE_M, AddressMode.IMMEDIATE_X):
            if operand_bytes:
                if len(operand_bytes) >= 2:
                    imm_val = operand_bytes[0] | (operand_bytes[1] << 8)
                else:
                    imm_val = operand_bytes[0]

                if opcode.mnemonic == "LDA":
                    self._reg_a = imm_val
                elif opcode.mnemonic == "LDY":
                    self._reg_y = imm_val
                # LDX already handled above

        # Track direct page changes
        if opcode.mnemonic == "TCD" and self._reg_a is not None:
            self._last_dp = self._reg_a

        # Reset register tracking on certain operations
        if opcode.mnemonic in ("PLA", "PLX", "PLY"):
            if opcode.mnemonic == "PLA":
                self._reg_a = None
            elif opcode.mnemonic == "PLX":
                self._reg_x = None
            elif opcode.mnemonic == "PLY":
                self._reg_y = None

        # Track push count for toolbox parameter annotation
        if opcode.mnemonic in ("PEA", "PHA", "PHX", "PHY"):
            self._push_count += 1
        elif opcode.mnemonic not in ("LDX", "LDA", "LDY", "JSL"):
            # Reset on non-push/non-load instructions (not part of toolbox setup)
            self._push_count = 0

        # Auto-generate toolbox call comments for JSL $E10000
        is_toolbox_call = False
        is_gsos_call = False
        if self.auto_io_comments and not comment:
            if opcode.mnemonic == "JSL" and branch_target == 0xE10000:
                is_toolbox_call = True
                if self._last_ldx_value is not None:
                    toolbox_comment = decode_tool_call(self._last_ldx_value)
                    if toolbox_comment and "Unknown" not in toolbox_comment:
                        # Include parameter count if we tracked pushes
                        if self._push_count > 0:
                            comment = f"Toolbox: {toolbox_comment} ({self._push_count} params pushed)"
                        else:
                            comment = f"Toolbox: {toolbox_comment}"
                        comment_source = "auto_toolbox"
                    self._last_ldx_value = None  # Reset after use
                self._push_count = 0  # Reset push count after call

            # GS/OS inline call (JSL $E100B0 followed by call number and parm block addr)
            elif opcode.mnemonic == "JSL" and branch_target == 0xE100B0:
                is_gsos_call = True
                comment = "GS/OS inline call (call# and pBlock follow)"
                comment_source = "auto_os"

            # ProDOS 16 call (JSL $E100A8)
            elif opcode.mnemonic == "JSL" and branch_target == 0xE100A8:
                is_gsos_call = True
                comment = "ProDOS 16 call (call# and pBlock follow)"
                comment_source = "auto_os"

            # GS/OS stack call (JSL $E100A0)
            elif opcode.mnemonic == "JSL" and branch_target == 0xE100A0:
                is_gsos_call = True
                comment = "GS/OS stack call (pBlock pointer on stack)"
                comment_source = "auto_os"

        # Detect toolbox error handling pattern (BCS/BCC after toolbox call)
        if self.auto_io_comments and not comment and self._last_was_toolbox_call:
            if opcode.mnemonic == "BCS":
                comment = "Branch to error handler if toolbox call failed (carry set)"
                comment_source = "auto_pattern"
            elif opcode.mnemonic == "BCC":
                comment = "Branch if toolbox call succeeded (carry clear)"
                comment_source = "auto_pattern"

        # Update toolbox call tracking
        self._last_was_toolbox_call = is_toolbox_call

        # Auto-generate processor mode comments for REP/SEP
        if self.auto_io_comments and not comment:
            if opcode.mnemonic in ("REP", "SEP") and operand_bytes:
                mode_comment = self._get_processor_mode_comment(opcode.mnemonic, operand_bytes[0])
                if mode_comment:
                    comment = mode_comment
                    comment_source = "auto_mode"

        # Auto-generate comments for common 65816 instructions
        if self.auto_io_comments and not comment:
            idiom_comment = self._get_idiom_comment(opcode.mnemonic, operand_str)
            if idiom_comment:
                comment = idiom_comment
                comment_source = "auto_idiom"

        # Add context for stores when we know the register value
        if self.auto_io_comments and not comment:
            if opcode.mnemonic == "STA" and self._reg_a is not None:
                if self._reg_a == 0:
                    comment = "Store zero (clear)"
                    comment_source = "auto_pattern"
                elif self._reg_a == 0xFFFF or self._reg_a == 0xFF:
                    comment = "Store -1 (all bits set)"
                    comment_source = "auto_pattern"
            elif opcode.mnemonic == "STX" and self._reg_x is not None:
                if self._reg_x == 0:
                    comment = "Store X=0 (clear)"
                    comment_source = "auto_pattern"
            elif opcode.mnemonic == "STY" and self._reg_y is not None:
                if self._reg_y == 0:
                    comment = "Store Y=0 (clear)"
                    comment_source = "auto_pattern"
            elif opcode.mnemonic == "STZ":
                comment = "Store zero (clear memory)"
                comment_source = "auto_idiom"

        # Check for deferred pattern comments
        if address in self._pattern_comments and not comment:
            comment = self._pattern_comments[address]
            comment_source = "auto_pattern"
            del self._pattern_comments[address]

        # Track instruction history and detect multi-instruction patterns
        if self.auto_io_comments:
            self._detect_patterns(opcode.mnemonic, address)

        # Detect backward branches (loops) and forward branches (skips)
        if self.auto_io_comments and not comment and branch_target is not None:
            if branch_target < address:
                # Backward branch = likely a loop
                if opcode.mnemonic in ("BRA", "BRL", "JMP"):
                    comment = "Loop back (unconditional)"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BNE":
                    comment = "Loop while not equal/not zero"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BEQ":
                    comment = "Loop while equal/zero"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BCC":
                    comment = "Loop while less than (unsigned)"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BCS":
                    comment = "Loop while greater/equal (unsigned)"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BPL":
                    comment = "Loop while positive"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BMI":
                    comment = "Loop while negative"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic in ("BVC", "BVS"):
                    comment = f"Loop on overflow flag ({opcode.mnemonic})"
                    comment_source = "auto_pattern"
            else:
                # Forward branch = skip/conditional block
                if opcode.mnemonic == "BEQ":
                    comment = "Skip if equal/zero"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BNE":
                    comment = "Skip if not equal/not zero"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BCS":
                    comment = "Skip if carry set (>= unsigned)"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BCC":
                    comment = "Skip if carry clear (< unsigned)"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BPL":
                    comment = "Skip if positive"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BMI":
                    comment = "Skip if negative"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BVC":
                    comment = "Skip if no overflow"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic == "BVS":
                    comment = "Skip if overflow"
                    comment_source = "auto_pattern"
                elif opcode.mnemonic in ("BRA", "BRL"):
                    comment = "Jump forward (unconditional skip)"
                    comment_source = "auto_pattern"

        # Check if this is a branch target
        is_target = address in self.branch_targets

        return DisasmLine(
            address=address,
            bytes=instr_bytes,
            mnemonic=opcode.mnemonic,
            operand=operand_str,
            comment=comment,
            label=label,
            is_branch_target=is_target,
            branch_target=branch_target,
            comment_source=comment_source,
        )

    def _format_operand(self, opcode: Opcode, operand: bytes, address: int) -> tuple[str, Optional[int]]:
        """Format the operand string and return branch target if applicable."""
        mode = opcode.mode
        branch_target = None

        if mode == AddressMode.IMPLIED:
            return "", None
        elif mode == AddressMode.ACCUMULATOR:
            return "A", None
        elif mode in (AddressMode.IMMEDIATE_8, AddressMode.IMMEDIATE_M, AddressMode.IMMEDIATE_X):
            if len(operand) == 1:
                return f"#${operand[0]:02X}", None
            else:
                val = operand[0] | (operand[1] << 8)
                return f"#${val:04X}", None
        elif mode == AddressMode.IMMEDIATE_16:
            val = operand[0] | (operand[1] << 8)
            return f"#${val:04X}", None
        elif mode == AddressMode.DIRECT:
            return f"${operand[0]:02X}", None
        elif mode == AddressMode.DIRECT_X:
            return f"${operand[0]:02X},X", None
        elif mode == AddressMode.DIRECT_Y:
            return f"${operand[0]:02X},Y", None
        elif mode == AddressMode.DIRECT_INDIRECT:
            return f"(${operand[0]:02X})", None
        elif mode == AddressMode.DIRECT_X_INDIRECT:
            return f"(${operand[0]:02X},X)", None
        elif mode == AddressMode.DIRECT_INDIRECT_Y:
            return f"(${operand[0]:02X}),Y", None
        elif mode == AddressMode.DIRECT_INDIRECT_LONG:
            return f"[${operand[0]:02X}]", None
        elif mode == AddressMode.DIRECT_INDIRECT_LONG_Y:
            return f"[${operand[0]:02X}],Y", None
        elif mode == AddressMode.ABSOLUTE:
            val = operand[0] | (operand[1] << 8)
            sym = self.symbols.get(val)
            if sym:
                return sym, val if opcode.mnemonic in ("JMP", "JSR") else None
            return f"${val:04X}", val if opcode.mnemonic in ("JMP", "JSR") else None
        elif mode == AddressMode.ABSOLUTE_X:
            val = operand[0] | (operand[1] << 8)
            return f"${val:04X},X", None
        elif mode == AddressMode.ABSOLUTE_Y:
            val = operand[0] | (operand[1] << 8)
            return f"${val:04X},Y", None
        elif mode == AddressMode.ABSOLUTE_INDIRECT:
            val = operand[0] | (operand[1] << 8)
            return f"(${val:04X})", None
        elif mode == AddressMode.ABSOLUTE_X_INDIRECT:
            val = operand[0] | (operand[1] << 8)
            return f"(${val:04X},X)", None
        elif mode == AddressMode.ABSOLUTE_LONG:
            val = operand[0] | (operand[1] << 8) | (operand[2] << 16)
            sym = self.symbols.get(val)
            if sym:
                return sym, val if opcode.mnemonic in ("JML", "JSL") else None
            return f"${val:06X}", val if opcode.mnemonic in ("JML", "JSL") else None
        elif mode == AddressMode.ABSOLUTE_LONG_X:
            val = operand[0] | (operand[1] << 8) | (operand[2] << 16)
            return f"${val:06X},X", None
        elif mode == AddressMode.ABSOLUTE_INDIRECT_LONG:
            val = operand[0] | (operand[1] << 8)
            return f"[${val:04X}]", None
        elif mode == AddressMode.RELATIVE_8:
            # Signed 8-bit offset
            offset = operand[0]
            if offset & 0x80:
                offset = offset - 256
            target = address + 2 + offset  # +2 for instruction size
            self.branch_targets.add(target)
            sym = self.symbols.get(target)
            if sym:
                return sym, target
            return f"${target:04X}", target
        elif mode == AddressMode.RELATIVE_16:
            # Signed 16-bit offset
            offset = operand[0] | (operand[1] << 8)
            if offset & 0x8000:
                offset = offset - 65536
            target = address + 3 + offset  # +3 for instruction size
            self.branch_targets.add(target)
            sym = self.symbols.get(target)
            if sym:
                return sym, target
            return f"${target:04X}", target
        elif mode == AddressMode.STACK_RELATIVE:
            return f"${operand[0]:02X},S", None
        elif mode == AddressMode.STACK_RELATIVE_INDIRECT_Y:
            return f"(${operand[0]:02X},S),Y", None
        elif mode == AddressMode.BLOCK_MOVE:
            # Machine-code byte order is dest,src (operand[0]=destbank,
            # operand[1]=srcbank) but assembler MVN/MVP syntax is src,dest.
            # Emit src first so the disassembly re-assembles to the same bytes.
            return f"${operand[1]:02X},${operand[0]:02X}", None

        return "???", None

    def _get_io_register_comment(self, operand_str: str) -> Optional[str]:
        """Extract I/O register name from operand for auto-comment.

        Detects Apple IIGS I/O register addresses ($C000-$C0FF) in operand
        strings and returns the register name with a brief description.

        Args:
            operand_str: The formatted operand string (e.g., "$C036", "$00C029")

        Returns:
            Comment string like "CYAREG - Config register" or None if no I/O access
        """
        if not operand_str:
            return None

        # Pattern to match I/O addresses: $C0xx or $00C0xx
        io_patterns = [
            r'\$(?:00)?C0([0-9A-Fa-f]{2})',  # $C0xx or $00C0xx
            r'\$([0-9A-Fa-f]{4,6})',          # Full addresses
        ]

        for pattern in io_patterns:
            match = re.search(pattern, operand_str)
            if match:
                addr_str = match.group(1)
                if len(addr_str) == 2:
                    # Just the low byte after $C0
                    io_addr = 0xC000 + int(addr_str, 16)
                else:
                    # Full address - check if it's in I/O range
                    full_addr = int(addr_str, 16)
                    if full_addr > 0xFFFF:
                        low_word = full_addr & 0xFFFF
                        if 0xC000 <= low_word <= 0xC0FF:
                            io_addr = low_word
                        else:
                            continue
                    elif 0xC000 <= full_addr <= 0xC0FF:
                        io_addr = full_addr
                    else:
                        continue

                # Look up in hw_registers module
                reg = get_register(io_addr)
                if reg:
                    return f"{reg.name} - {reg.description}"

        return None

    def _get_processor_mode_comment(self, mnemonic: str, flags: int) -> Optional[str]:
        """Generate a comment describing processor mode changes.

        Args:
            mnemonic: "REP" or "SEP"
            flags: The flag byte operand

        Returns:
            Human-readable description of the mode change
        """
        parts = []

        if mnemonic == "REP":
            # REP clears flags -> enables larger registers
            if flags & 0x20:
                parts.append("A=16-bit")
            if flags & 0x10:
                parts.append("X/Y=16-bit")
            if flags & 0x08:
                parts.append("D=0")
            if flags & 0x01:
                parts.append("C=0")
            if flags & 0x02:
                parts.append("Z=0")
            if flags & 0x40:
                parts.append("V=0")
            if flags & 0x80:
                parts.append("N=0")
        elif mnemonic == "SEP":
            # SEP sets flags -> enables smaller registers
            if flags & 0x20:
                parts.append("A=8-bit")
            if flags & 0x10:
                parts.append("X/Y=8-bit")
            if flags & 0x08:
                parts.append("D=1 (BCD mode)")
            if flags & 0x04:
                parts.append("I=1 (IRQ disabled)")

        if not parts:
            return None

        # Common patterns get concise names
        if flags == 0x30:
            return "16-bit mode (A, X/Y)" if mnemonic == "REP" else "8-bit mode (A, X/Y)"
        if flags == 0x20:
            return "16-bit accumulator" if mnemonic == "REP" else "8-bit accumulator"
        if flags == 0x10:
            return "16-bit index regs" if mnemonic == "REP" else "8-bit index regs"

        return ", ".join(parts)

    # Well-known Apple IIGS constants and magic numbers
    _KNOWN_CONSTANTS = {
        # Toolbox dispatch vectors
        0xE10000: "Toolbox dispatch vector",
        0xE10004: "Toolbox secondary dispatch",
        0xE10008: "Toolbox tertiary dispatch",

        # Important ROM addresses
        0xFC0000: "Memory Manager base",
        0xFE0000: "Tool Locator base",
        0xFF0000: "Firmware base",

        # System vectors (bank $00)
        0x0000FC: "COP vector (native)",
        0x0000FE: "BRK vector (native)",
        0x0000EA: "NMI vector (native)",
        0x0000EE: "IRQ vector (native)",
        0x00FFFA: "NMI vector (emulation)",
        0x00FFFC: "RESET vector",
        0x00FFFE: "IRQ/BRK vector (emulation)",

        # ProDOS 16 / GS/OS entry points
        0xE100A8: "ProDOS 16 entry",
        0xE100B0: "GS/OS entry (inline)",
        0xE100A0: "GS/OS entry (stack)",

        # Common error codes
        0x0001: "Error: bad input parameter",
        0x0004: "Error: out of memory",
        0x0007: "Error: invalid reference",
        0x0022: "Error: resource not found",
        0x0025: "Error: invalid handle",
        0x0027: "Error: out of range",
        0x0044: "Error: path not found",
        0x0045: "Error: volume not found",
        0x0046: "Error: file not found",

        # Tool startup/shutdown
        0x0000: "Zero (NULL pointer or success)",
        0xFFFF: "All bits set (-1 or max value)",

        # Memory Manager attributes
        0x8000: "attrLocked (handle locked)",
        0x4000: "attrFixed (fixed address)",
        0x2000: "attrPurge1 (purgeable level 1)",
        0x1000: "attrPurge2 (purgeable level 2)",
        0x0800: "attrPurge3 (purgeable level 3)",
        0x0400: "attrNoCross (don't cross bank boundary)",
        0x0200: "attrNoSpec (no special memory)",
        0x0100: "attrPage (page aligned)",
        0x00C0: "attrBank (specific bank)",

        # NOTE: This is a FLAT immediate-value lookup with no tool/call context,
        # so context-dependent small constants (QuickDraw pen modes 0x0000-0x0003,
        # Window Manager flags 0x8000/0x4000/0x2000, Event-type codes 0x0001-0x000F)
        # were intentionally REMOVED: their keys collided with the entries above
        # and with each other, and Python dict literals silently keep the LAST
        # colliding value -- so keeping them produced wrong auto-comments (e.g.
        # 0x0000 annotated as "modeCopy" instead of "Zero"). Do NOT re-add
        # ambiguous per-context constants here; disambiguating them correctly
        # requires selecting by surrounding tool context (see audit romiigs-core
        # disasm.py:1027), which this table does not do.
    }

    # GS/OS and ProDOS 16 call numbers
    _GSOS_CALLS = {
        # Class 0 (ProDOS 16 compatible)
        0x0001: "CREATE",
        0x0002: "DESTROY",
        0x0004: "CHANGE_PATH",
        0x0005: "SET_FILE_INFO",
        0x0006: "GET_FILE_INFO",
        0x0008: "VOLUME",
        0x0009: "SET_PREFIX",
        0x000A: "GET_PREFIX",
        0x000B: "CLEAR_BACKUP",
        0x0010: "OPEN",
        0x0011: "NEWLINE",
        0x0012: "READ",
        0x0013: "WRITE",
        0x0014: "CLOSE",
        0x0015: "FLUSH",
        0x0016: "SET_MARK",
        0x0017: "GET_MARK",
        0x0018: "SET_EOF",
        0x0019: "GET_EOF",
        0x001A: "SET_LEVEL",
        0x001B: "GET_LEVEL",
        0x001C: "GET_DIR_ENTRY",
        0x0020: "GET_DEV_NUM",
        0x0021: "GET_LAST_DEV",
        0x0022: "READ_BLOCK",
        0x0023: "WRITE_BLOCK",
        0x0024: "FORMAT",
        0x0025: "ERASE_DISK",
        0x0027: "GET_NAME",
        0x0028: "GET_BOOT_VOL",
        0x0029: "QUIT",
        0x002C: "D_INFO",
        # Class 1 (GS/OS)
        0x2001: "CreateGS",
        0x2002: "DestroyGS",
        0x2004: "ChangePathGS",
        0x2005: "SetFileInfoGS",
        0x2006: "GetFileInfoGS",
        0x2008: "VolumeGS",
        0x2009: "SetPrefixGS",
        0x200A: "GetPrefixGS",
        0x200B: "ClearBackupGS",
        0x200C: "SetSysPrefsGS",
        0x200D: "NullGS",
        0x200E: "ExpandPathGS",
        0x200F: "GetSysPrefsGS",
        0x2010: "OpenGS",
        0x2011: "NewLineGS",
        0x2012: "ReadGS",
        0x2013: "WriteGS",
        0x2014: "CloseGS",
        0x2015: "FlushGS",
        0x2016: "SetMarkGS",
        0x2017: "GetMarkGS",
        0x2018: "SetEOFGS",
        0x2019: "GetEOFGS",
        0x201A: "SetLevelGS",
        0x201B: "GetLevelGS",
        0x201C: "GetDirEntryGS",
        0x201D: "BeginSessionGS",
        0x201E: "EndSessionGS",
        0x201F: "SessionStatusGS",
        0x2020: "GetDevNumGS",
        0x2024: "FormatGS",
        0x2025: "EraseDiskGS",
        0x2026: "ResetCacheGS",
        0x2027: "GetNameGS",
        0x2028: "GetBootVolGS",
        0x2029: "QuitGS",
        0x202A: "GetVersionGS",
        0x202B: "GetFSTInfoGS",
        0x202C: "DInfoGS",
        0x202D: "DStatusGS",
        0x202E: "DControlGS",
        0x202F: "DReadGS",
        0x2030: "DWriteGS",
        0x2031: "BindIntGS",
        0x2032: "UnbindIntGS",
        0x2033: "FSTSpecificGS",
        0x2034: "AddNotifyProcGS",
        0x2035: "DelNotifyProcGS",
        0x2036: "DRenameGS",
        0x2037: "GetStdRefNumGS",
        0x2038: "GetRefNumGS",
        0x2039: "GetRefInfoGS",
        0x203A: "SetStdRefNumGS",
    }

    # Known handle/pointer structure field offsets
    _STRUCTURE_FIELDS = {
        # GrafPort structure (QuickDraw)
        "GrafPort": {
            0x00: "portRect.y1",
            0x02: "portRect.x1",
            0x04: "portRect.y2",
            0x06: "portRect.x2",
            0x14: "pnLoc.v (pen Y)",
            0x16: "pnLoc.h (pen X)",
            0x18: "pnSize.v",
            0x1A: "pnSize.h",
            0x1C: "pnMode",
            0x24: "txFont",
            0x26: "txFace",
            0x28: "txMode",
            0x2A: "txSize",
        },
        # Window record
        "WindowRecord": {
            0x00: "port (GrafPort)",
            0x04: "wDefProc",
            0x08: "wRefCon",
            0x0C: "wContDraw",
            0x10: "wFrame",
        },
        # Event record
        "EventRecord": {
            0x00: "what (event type)",
            0x02: "message",
            0x06: "when (tick count)",
            0x0A: "where.v",
            0x0C: "where.h",
            0x0E: "modifiers",
        },
        # Handle structure (dereferenced)
        "Handle": {
            0x00: "master pointer (low)",
            0x02: "master pointer (high)",
        },
    }

    # Apple IIGS memory map regions (for absolute address annotation)
    _MEMORY_REGIONS = [
        # (start, end, description)
        (0x000000, 0x0000FF, "Direct page / Zero page"),
        (0x000100, 0x0001FF, "Stack area"),
        (0x000200, 0x0003FF, "I/O buffer / System use"),
        (0x000400, 0x0007FF, "Text page 1"),
        (0x000800, 0x000BFF, "Text page 2"),
        (0x002000, 0x003FFF, "Hi-res page 1"),
        (0x004000, 0x005FFF, "Hi-res page 2"),
        (0x00C000, 0x00C0FF, "I/O soft switches"),
        (0x00C100, 0x00CFFF, "Peripheral ROM space"),
        (0xE00000, 0xE0FFFF, "Bank $E0 (slow RAM / shadowed)"),
        (0xE10000, 0xE1FFFF, "Bank $E1 (super hi-res / I/O / shadowed)"),
        (0xE12000, 0xE19FFF, "Super hi-res graphics memory"),
        (0xE19D00, 0xE19DFF, "SHR scan line control bytes (SCBs)"),
        (0xE19E00, 0xE19FFF, "SHR color palettes"),
        (0xFC0000, 0xFCFFFF, "ROM bank $FC (Memory Manager, SANE, Sound, ADB)"),
        (0xFD0000, 0xFDFFFF, "ROM bank $FD (Window, Menu, Control, NoteSynth)"),
        (0xFE0000, 0xFEFFFF, "ROM bank $FE (Tool Locator, QuickDraw, Event Mgr)"),
        (0xFF0000, 0xFFFFFF, "ROM bank $FF (Firmware, Monitor, AppleSoft)"),
    ]

    # Common direct page variable offsets (when DP base is known)
    _DIRECT_PAGE_VARS = {
        # Zero page / system globals (DP = $0000)
        0x00: {
            0x00: "USESSION (bank $00)",
            0x01: "USESSION+1",
            0x10: "USERSP",
            0x12: "USERSTK",
            0x19: "TOOLERR",
            0x1B: "TOESSION",
        },
        # Memory Manager work area
        "MemoryManager": {
            0x00: "MMWorkPtr",
            0x04: "MMHandleHead",
            0x08: "MMPurgeLev",
            0x0A: "MMAttr",
        },
        # QuickDraw globals
        "QuickDraw": {
            0x00: "thePort",
            0x04: "portBounds",
            0x0C: "randSeed",
        },
    }

    # Common bit patterns for masks and flags
    _BIT_PATTERNS = {
        # Single bits
        0x01: "bit 0",
        0x02: "bit 1",
        0x04: "bit 2",
        0x08: "bit 3",
        0x10: "bit 4",
        0x20: "bit 5 (M flag in REP/SEP)",
        0x40: "bit 6",
        0x80: "bit 7 (high bit / sign)",
        # Common masks
        0x0F: "low nibble mask",
        0xF0: "high nibble mask",
        0x7F: "7-bit mask (ASCII)",
        0xFF: "byte mask",
        0x00FF: "low byte mask",
        0xFF00: "high byte mask",
        0x0FFF: "12-bit mask",
        0xFFFF: "word mask / -1",
        # REP/SEP specific
        0x30: "M+X flags (8/16-bit mode)",
        # Keyboard modifiers
        0x0100: "Apple key modifier",
        0x0200: "Shift key modifier",
        0x0400: "Caps Lock modifier",
        0x0800: "Control key modifier",
        0x2000: "Option key modifier",
    }

    # Common 65816 instruction idioms with explanatory comments
    _IDIOM_COMMENTS = {
        # Mode switching
        "XCE": "Exchange carry and emulation flags",
        "CLC": "Clear carry (prepare for ADC or indicate success)",
        "SEC": "Set carry (prepare for SBC or indicate error)",

        # No operation
        "NOP": "No operation (timing delay or alignment)",

        # Bank register operations
        "PHB": "Push data bank register",
        "PLB": "Pull data bank register",
        "PHK": "Push program bank register",

        # Direct page operations
        "PHD": "Push direct page register",
        "PLD": "Pull direct page register",
        "TCD": "Transfer A to direct page",
        "TDC": "Transfer direct page to A",

        # Stack pointer operations
        "TCS": "Transfer A to stack pointer",
        "TSC": "Transfer stack pointer to A",
        "TXS": "Transfer X to stack pointer",
        "TSX": "Transfer stack pointer to X",

        # Native mode specific
        "XBA": "Exchange A high/low bytes",
        "STP": "Stop processor",
        "WAI": "Wait for interrupt",

        # Block moves
        "MVN": "Block move negative (decrement)",
        "MVP": "Block move positive (increment)",
    }

    def _get_idiom_comment(self, mnemonic: str, operand: str) -> Optional[str]:
        """Generate comments for common 65816 idioms.

        Args:
            mnemonic: The instruction mnemonic
            operand: The formatted operand string

        Returns:
            Comment string or None
        """
        # Direct lookup for simple cases
        if mnemonic in self._IDIOM_COMMENTS:
            return self._IDIOM_COMMENTS[mnemonic]

        # PEA with specific values (common for toolbox parameters)
        if mnemonic == "PEA":
            # Check for common pushed values
            if operand == "#$0000" or operand == "$0000":
                return "Push word: 0 (NULL or result space)"
            # Check for bank references
            if operand.startswith("#$") or operand.startswith("$"):
                try:
                    val = int(operand.replace("#", "").replace("$", ""), 16)
                    # Check known constants
                    if val in self._KNOWN_CONSTANTS:
                        return f"Push param: {self._KNOWN_CONSTANTS[val]}"
                    # Check for ROM/RAM bank addresses
                    if 0xE0 <= (val >> 8) <= 0xFF:
                        return f"Push address word (ROM/toolbox bank ${val >> 8:02X})"
                    if (val >> 8) == 0x00 or (val >> 8) == 0x01:
                        return f"Push address word (low RAM bank ${val >> 8:02X})"
                    # Small values are often sizes or counts
                    if val <= 0x00FF:
                        return f"Push param: ${val:02X} ({val})"
                except ValueError:
                    pass

        # PER (push effective relative)
        if mnemonic == "PER":
            return "Push effective relative address"

        # PEI (push effective indirect)
        if mnemonic == "PEI":
            return "Push effective indirect address"

        # RTL vs RTS
        if mnemonic == "RTL":
            return "Return long (pull 24-bit PC)"
        if mnemonic == "RTI":
            return "Return from interrupt"

        # BRK with signature - often used for debugging or system calls
        if mnemonic == "BRK":
            if operand:
                try:
                    sig = int(operand.replace("#", "").replace("$", ""), 16)
                    if sig == 0x00:
                        return "BRK: debugger breakpoint"
                    elif sig == 0xA5:
                        return "BRK $A5: GSBug break signature"
                    else:
                        return f"BRK: software interrupt (sig ${sig:02X})"
                except ValueError:
                    return f"BRK: software interrupt ({operand})"
            return "BRK: software interrupt"

        # WDM - reserved opcode, commonly used as debugger signature
        if mnemonic == "WDM":
            if operand:
                try:
                    sig = int(operand.replace("#", "").replace("$", ""), 16)
                    if sig == 0x42:
                        return "WDM $42: GSBug trace signature"
                    else:
                        return f"WDM: debugger signature ${sig:02X}"
                except ValueError:
                    return f"WDM: debugger signature ({operand})"
            return "WDM: reserved (debugger signature)"

        # COP - coprocessor instruction, used for various system functions
        if mnemonic == "COP":
            if operand:
                try:
                    sig = int(operand.replace("#", "").replace("$", ""), 16)
                    if sig == 0x00:
                        return "COP $00: IIgs system call"
                    elif sig == 0x7F:
                        return "COP $7F: debugger entry"
                    else:
                        return f"COP: coprocessor call (sig ${sig:02X})"
                except ValueError:
                    return f"COP: coprocessor call ({operand})"
            return "COP: coprocessor instruction"

        # Stack-relative accesses (common in toolbox parameter passing)
        if ",S" in operand:
            # Parse stack offset
            match = re.match(r'\$([0-9A-Fa-f]+),S', operand)
            if match:
                offset = int(match.group(1), 16)
                if mnemonic in ("LDA", "LDX", "LDY"):
                    if offset <= 0x10:
                        return f"Load from stack frame (local var or param at SP+${offset:02X})"
                    else:
                        return f"Load from caller's stack frame (SP+${offset:02X})"
                elif mnemonic in ("STA", "STX", "STY"):
                    if offset <= 0x10:
                        return f"Store to stack frame (local var at SP+${offset:02X})"
                    else:
                        return f"Store to caller's stack frame (SP+${offset:02X})"

        # Long indirect addressing (handle dereference)
        if operand.startswith("[") and operand.endswith("]"):
            dp_match = re.match(r'\[\$([0-9A-Fa-f]+)\]', operand)
            if dp_match:
                dp_addr = int(dp_match.group(1), 16)
                if mnemonic in ("LDA", "LDX", "LDY"):
                    return f"Load via handle/pointer at DP+${dp_addr:02X}"
                elif mnemonic in ("STA", "STX", "STY"):
                    return f"Store via handle/pointer at DP+${dp_addr:02X}"
                elif mnemonic == "JML":
                    return f"Jump via vector at DP+${dp_addr:02X}"

        # Long indirect indexed (handle + offset)
        if operand.startswith("[") and "],Y" in operand:
            dp_match = re.match(r'\[\$([0-9A-Fa-f]+)\],Y', operand)
            if dp_match:
                dp_addr = int(dp_match.group(1), 16)
                if mnemonic in ("LDA", "LDX", "LDY"):
                    return f"Load from handle+Y (struct field access)"
                elif mnemonic in ("STA", "STX", "STY"):
                    return f"Store to handle+Y (struct field access)"

        # CLI/SEI
        if mnemonic == "CLI":
            return "Enable interrupts"
        if mnemonic == "SEI":
            return "Disable interrupts"

        # Decimal mode
        if mnemonic == "SED":
            return "Set decimal mode (BCD arithmetic)"
        if mnemonic == "CLD":
            return "Clear decimal mode (binary arithmetic)"

        # Check for known constant values in immediate operands
        if operand.startswith("#$"):
            try:
                val = int(operand[2:].split(",")[0], 16)
                # First check known constants
                if val in self._KNOWN_CONSTANTS:
                    const_desc = self._KNOWN_CONSTANTS[val]
                    if mnemonic in ("LDA", "LDX", "LDY"):
                        return f"Load constant: {const_desc}"
                    elif mnemonic == "CMP":
                        return f"Compare with: {const_desc}"
                    elif mnemonic == "CPX":
                        return f"Compare X with: {const_desc}"
                    elif mnemonic == "CPY":
                        return f"Compare Y with: {const_desc}"
                    elif mnemonic == "AND":
                        return f"Mask with: {const_desc}"
                    elif mnemonic == "ORA":
                        return f"Set bits: {const_desc}"

                # Check bit patterns for AND/ORA/EOR
                if val in self._BIT_PATTERNS:
                    pattern_desc = self._BIT_PATTERNS[val]
                    if mnemonic == "AND":
                        return f"Mask: {pattern_desc}"
                    elif mnemonic == "ORA":
                        return f"Set: {pattern_desc}"
                    elif mnemonic == "EOR":
                        return f"Toggle: {pattern_desc}"
                    elif mnemonic == "BIT":
                        return f"Test: {pattern_desc}"

                # Detect negative numbers (high bit set in 8-bit or 16-bit)
                if mnemonic in ("LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "ADC", "SBC"):
                    if val == 0xFF or val == 0xFFFF:
                        return f"{mnemonic}: -1 (all bits set)"
                    elif val >= 0x80 and val <= 0xFF:
                        signed_val = val - 256
                        return f"{mnemonic}: {signed_val} (signed 8-bit)"
                    elif val >= 0x8000 and val <= 0xFFFF:
                        signed_val = val - 65536
                        return f"{mnemonic}: {signed_val} (signed 16-bit)"

            except ValueError:
                pass

        # Check for known structure field offsets in indexed Y access
        if ",Y" in operand and mnemonic in ("LDA", "STA", "LDX", "STX"):
            # Try to extract offset for indexed access
            match = re.match(r'\(?\$([0-9A-Fa-f]+)\)?,Y', operand)
            if match:
                try:
                    offset = int(match.group(1), 16)
                    # Check common structure types
                    for struct_name, fields in self._STRUCTURE_FIELDS.items():
                        if offset in fields:
                            field_name = fields[offset]
                            if mnemonic in ("LDA", "LDX"):
                                return f"Load {struct_name}.{field_name}"
                            else:
                                return f"Store {struct_name}.{field_name}"
                except ValueError:
                    pass

        # Check for long absolute addresses (memory region annotation)
        if mnemonic in ("LDA", "STA", "LDX", "STX", "LDY", "STY", "JML", "JSL"):
            # Match long absolute addresses like $E12000
            abs_match = re.match(r'\$([0-9A-Fa-f]{5,6})(?:,|$)', operand)
            if abs_match:
                try:
                    addr = int(abs_match.group(1), 16)
                    for start, end, desc in self._MEMORY_REGIONS:
                        if start <= addr <= end:
                            if mnemonic in ("LDA", "LDX", "LDY"):
                                return f"Load from {desc}"
                            elif mnemonic in ("STA", "STX", "STY"):
                                return f"Store to {desc}"
                            elif mnemonic in ("JML", "JSL"):
                                return f"Call/jump to {desc}"
                            break
                except ValueError:
                    pass

        return None

    # Multi-instruction patterns: (pattern_tuple, pattern_comment, applies_to_index)
    # applies_to_index: which instruction in the sequence gets the comment (0 = first, -1 = last)
    _MULTI_PATTERNS = [
        # Mode switching
        (("CLC", "XCE"), "Switch to native mode", -1),
        (("SEC", "XCE"), "Switch to emulation mode", -1),

        # Bank register patterns
        (("PHB", "PHK", "PLB"), "Bank switch: save DBR, set DBR=PBR", 0),
        (("PHB", "PHA", "PLB"), "Bank switch: save DBR, set DBR from A", 0),
        (("PHA", "PLB"), "Set DBR from A low byte", 0),

        # Direct page setup
        (("PHD", "TCD"), "Save and set direct page from A", 0),
        (("TSC", "TCD"), "Set direct page to stack pointer", -1),
        (("TDC", "TAX"), "Save direct page to X", 0),
        (("TXA", "TCD"), "Restore direct page from X", -1),

        # Stack frame patterns
        (("TSC", "SEC", "SBC"), "Allocate stack frame", 0),
        (("TSC", "CLC", "ADC"), "Deallocate stack frame", 0),
        (("PLD", "PLB"), "Restore direct page and data bank (epilogue)", 0),
        (("PHB", "PHD"), "Save data bank and direct page (prologue)", 0),

        # Register preservation
        (("PHA", "PHX"), "Save A and X registers", 0),
        (("PHA", "PHY"), "Save A and Y registers", 0),
        (("PHX", "PHY"), "Save X and Y registers", 0),
        (("PHA", "PHX", "PHY"), "Save all registers (A, X, Y)", 0),
        (("PLY", "PLX", "PLA"), "Restore all registers (Y, X, A)", 0),

        # Null pointer check pattern
        (("ORA", "BEQ"), "Check for NULL (zero) pointer", 0),
        (("ORA", "BNE"), "Check for non-NULL pointer", 0),

        # Common comparison patterns
        (("CMP", "BEQ"), "Compare and branch if equal", 0),
        (("CMP", "BNE"), "Compare and branch if not equal", 0),
        (("CMP", "BCS"), "Compare and branch if greater/equal (unsigned)", 0),
        (("CMP", "BCC"), "Compare and branch if less (unsigned)", 0),

        # Interrupt handling
        (("PHP", "SEI"), "Save flags and disable interrupts", 0),
        (("CLI", "PLP"), "Enable interrupts and restore flags", -1),
    ]

    def _detect_patterns(self, mnemonic: str, address: int):
        """Detect multi-instruction patterns and queue comments.

        Maintains a sliding window of recent instructions to detect
        common 65816 idioms that span multiple instructions.

        Args:
            mnemonic: Current instruction mnemonic
            address: Current instruction address
        """
        # Add to history with address
        self._instr_history.append((mnemonic, address))

        # Keep history limited
        if len(self._instr_history) > 4:
            self._instr_history.pop(0)

        # Check for pattern matches
        history_mnemonics = tuple(m for m, _ in self._instr_history)

        for pattern, comment, apply_idx in self._MULTI_PATTERNS:
            pattern_len = len(pattern)
            if len(history_mnemonics) >= pattern_len:
                # Check if recent history ends with this pattern
                if history_mnemonics[-pattern_len:] == pattern:
                    # Get the address where comment should be applied
                    target_addr = self._instr_history[apply_idx][1]
                    # Only set if no existing comment
                    if target_addr not in self.comments:
                        self._pattern_comments[target_addr] = comment
                    break  # Only match one pattern

    def _update_flags(self, opcode: int, operand: bytes):
        """Update processor flags based on REP/SEP instructions."""
        if opcode == 0xC2 and operand:  # REP
            flags = operand[0]
            if flags & 0x20:  # M flag
                self.m_flag = False  # 16-bit accumulator
            if flags & 0x10:  # X flag
                self.x_flag = False  # 16-bit index
        elif opcode == 0xE2 and operand:  # SEP
            flags = operand[0]
            if flags & 0x20:  # M flag
                self.m_flag = True  # 8-bit accumulator
            if flags & 0x10:  # X flag
                self.x_flag = True  # 8-bit index
        elif opcode == 0xFB:  # XCE
            # Exchange carry and emulation - toggle state
            self.e_flag = not self.e_flag
            if self.e_flag:
                self.m_flag = True
                self.x_flag = True

    def disassemble_range(self, data: bytes, start_address: int,
                          end_address: Optional[int] = None) -> list[DisasmLine]:
        """Disassemble a range of bytes.

        When a RegionMap is set via set_region_map(), non-code regions
        are emitted as data directives instead of instruction disassembly.

        Args:
            data: The byte data to disassemble
            start_address: Starting address
            end_address: Optional ending address (defaults to end of data)

        Returns:
            List of DisasmLine objects
        """
        if end_address is None:
            end_address = start_address + len(data)

        # Reset pattern detection state for new range
        self._instr_history.clear()
        self._pattern_comments.clear()
        self._last_ldx_value = None
        self._last_was_toolbox_call = False
        self._push_count = 0
        self._reg_a = None
        self._reg_x = None
        self._reg_y = None
        self._last_dp = None

        # Reset processor register-width flags to the 65816 power-on /
        # emulation default (8-bit A + index, emulation on). Without this a
        # stale 16-bit mode left by REP/XCE in a prior range would leak into
        # this one on a shared Disassembler, mis-sizing IMMEDIATE_M/X operands.
        self.m_flag = True
        self.x_flag = True
        self.e_flag = True

        lines = []
        offset = 0
        address = start_address

        while address < end_address and offset < len(data):
            # Check region map for data regions
            if self._region_map is not None:
                region = self._region_map.get_region_at(address)
                if region is not None and self._is_data_region(region.region_type):
                    # Reset pattern state - patterns don't span data regions
                    self._instr_history.clear()
                    self._last_ldx_value = None
                    self._last_was_toolbox_call = False
                    self._push_count = 0
                    self._reg_a = None
                    self._reg_x = None
                    self._reg_y = None
                    data_lines = self._emit_data_directive(
                        data, offset, address, region, end_address)
                    lines.extend(data_lines)
                    total = sum(len(dl.bytes) for dl in data_lines)
                    if total == 0:
                        total = 1
                    offset += total
                    address += total
                    continue

            line = self.disassemble_instruction(data[offset:], address)
            lines.append(line)

            instr_size = len(line.bytes)
            if instr_size == 0:
                instr_size = 1  # Prevent infinite loop

            offset += instr_size
            address += instr_size

        # Second pass: apply any deferred pattern comments
        if self._pattern_comments:
            for line in lines:
                if line.address in self._pattern_comments and not line.comment:
                    line.comment = self._pattern_comments[line.address]
                    line.comment_source = "auto_pattern"
            self._pattern_comments.clear()

        return lines

    def _is_data_region(self, region_type) -> bool:
        """Check if a RegionType should be rendered as data."""
        from .region_map import RegionType
        return region_type in (
            RegionType.DATA_BYTE, RegionType.DATA_WORD, RegionType.DATA_LONG,
            RegionType.DATA_DWORD,
            RegionType.STRING_ASCII, RegionType.STRING_HIGH,
            RegionType.STRING_PASCAL, RegionType.STRING_C,
            RegionType.TABLE_JUMP, RegionType.TABLE_DISPATCH,
            RegionType.TABLE_DATA,
            RegionType.POINTER, RegionType.POINTER_TABLE,
            RegionType.FILL, RegionType.VECTOR, RegionType.HEADER,
            RegionType.STRUCTURE,
        )

    def _emit_data_directive(self, data: bytes, offset: int, address: int,
                             region, end_address: int) -> list[DisasmLine]:
        """Emit data directive lines for a data region."""
        from .region_map import RegionType

        rt = region.region_type
        # Calculate how many bytes of this region remain in our view
        region_end = min(region.end, end_address)
        view_end = min(region_end, address + (len(data) - offset))
        count = view_end - address

        if count <= 0:
            return [DisasmLine(address, bytes([data[offset]]) if offset < len(data) else b'',
                               "DC.B", f"${data[offset]:02X}" if offset < len(data) else "",
                               is_data=True, data_directive="DC.B")]

        label = self.symbols.get(address, region.label if region.label else "")
        comment = self.comments.get(address, "")

        if rt == RegionType.FILL:
            fill_byte = region.metadata.get("fill_byte", 0x00)
            raw = bytes(data[offset:offset + count])
            return [DisasmLine(
                address=address, bytes=raw,
                mnemonic="DS.B", operand=f"{count},${fill_byte:02X}",
                comment=comment, label=label,
                is_data=True, data_directive="DS.B",
            )]

        if rt in (RegionType.STRING_ASCII, RegionType.STRING_C,
                  RegionType.STRING_HIGH, RegionType.STRING_PASCAL):
            text = region.metadata.get("text", "")
            raw = bytes(data[offset:offset + count])
            display = text if text else raw.decode("ascii", errors="replace")
            return [DisasmLine(
                address=address, bytes=raw,
                mnemonic="DC.S", operand=f'"{display}"',
                comment=comment, label=label,
                is_data=True, data_directive="DC.S",
            )]

        if rt == RegionType.DATA_WORD:
            return self._emit_word_data(data, offset, address, count, label, comment)

        if rt == RegionType.DATA_LONG:
            return self._emit_long_data(data, offset, address, count, label, comment)

        if rt in (RegionType.TABLE_JUMP, RegionType.TABLE_DISPATCH,
                  RegionType.POINTER_TABLE):
            entry_size = region.metadata.get("entry_size", 2)
            if entry_size == 3:
                return self._emit_long_data(data, offset, address, count, label, comment)
            return self._emit_word_data(data, offset, address, count, label, comment)

        if rt == RegionType.POINTER:
            ptr_size = region.metadata.get("pointer_size", 3)
            if ptr_size == 3 and count >= 3:
                val = data[offset] | (data[offset + 1] << 8) | (data[offset + 2] << 16)
                raw = bytes(data[offset:offset + 3])
                sym = self.symbols.get(val, "")
                operand = sym if sym else f"${val:06X}"
                return [DisasmLine(
                    address=address, bytes=raw,
                    mnemonic="DC.L", operand=operand,
                    comment=comment, label=label,
                    is_data=True, data_directive="DC.L",
                )]
            elif count >= 2:
                val = data[offset] | (data[offset + 1] << 8)
                raw = bytes(data[offset:offset + 2])
                sym = self.symbols.get(val, "")
                operand = sym if sym else f"${val:04X}"
                return [DisasmLine(
                    address=address, bytes=raw,
                    mnemonic="DC.W", operand=operand,
                    comment=comment, label=label,
                    is_data=True, data_directive="DC.W",
                )]

        if rt == RegionType.VECTOR:
            if count >= 2:
                val = data[offset] | (data[offset + 1] << 8)
                raw = bytes(data[offset:offset + 2])
                vec_label = region.label if region.label else ""
                sym = self.symbols.get(val, "")
                operand = sym if sym else f"${val:04X}"
                return [DisasmLine(
                    address=address, bytes=raw,
                    mnemonic="DC.W", operand=operand,
                    comment=vec_label if not comment else comment,
                    label=label,
                    is_data=True, data_directive="DC.W",
                )]

        # Default: emit as DC.B lines (up to 8 bytes per line)
        return self._emit_byte_data(data, offset, address, count, label, comment)

    def _emit_byte_data(self, data: bytes, offset: int, address: int,
                        count: int, label: str, comment: str) -> list[DisasmLine]:
        """Emit DC.B directives for a byte data region."""
        lines = []
        bytes_per_line = 8
        i = 0
        while i < count:
            chunk = min(bytes_per_line, count - i)
            raw = bytes(data[offset + i:offset + i + chunk])
            hex_vals = ",".join(f"${b:02X}" for b in raw)
            lines.append(DisasmLine(
                address=address + i, bytes=raw,
                mnemonic="DC.B", operand=hex_vals,
                comment=comment if i == 0 else "",
                label=label if i == 0 else "",
                is_data=True, data_directive="DC.B",
            ))
            i += chunk
        return lines

    def _emit_word_data(self, data: bytes, offset: int, address: int,
                        count: int, label: str, comment: str) -> list[DisasmLine]:
        """Emit DC.W directives for word data."""
        lines = []
        i = 0
        while i + 1 < count:
            val = data[offset + i] | (data[offset + i + 1] << 8)
            raw = bytes(data[offset + i:offset + i + 2])
            sym = self.symbols.get(val, "")
            operand = sym if sym else f"${val:04X}"
            lines.append(DisasmLine(
                address=address + i, bytes=raw,
                mnemonic="DC.W", operand=operand,
                comment=comment if i == 0 else "",
                label=label if i == 0 else "",
                is_data=True, data_directive="DC.W",
            ))
            i += 2
        # Handle odd trailing byte
        if i < count:
            raw = bytes([data[offset + i]])
            lines.append(DisasmLine(
                address=address + i, bytes=raw,
                mnemonic="DC.B", operand=f"${data[offset + i]:02X}",
                is_data=True, data_directive="DC.B",
            ))
        return lines

    def _emit_long_data(self, data: bytes, offset: int, address: int,
                        count: int, label: str, comment: str) -> list[DisasmLine]:
        """Emit DC.L directives for long (24-bit) data."""
        lines = []
        i = 0
        while i + 2 < count:
            val = data[offset + i] | (data[offset + i + 1] << 8) | (data[offset + i + 2] << 16)
            raw = bytes(data[offset + i:offset + i + 3])
            sym = self.symbols.get(val, "")
            operand = sym if sym else f"${val:06X}"
            lines.append(DisasmLine(
                address=address + i, bytes=raw,
                mnemonic="DC.L", operand=operand,
                comment=comment if i == 0 else "",
                label=label if i == 0 else "",
                is_data=True, data_directive="DC.L",
            ))
            i += 3
        # Handle trailing bytes
        while i < count:
            raw = bytes([data[offset + i]])
            lines.append(DisasmLine(
                address=address + i, bytes=raw,
                mnemonic="DC.B", operand=f"${data[offset + i]:02X}",
                is_data=True, data_directive="DC.B",
            ))
            i += 1
        return lines

    def format_line(self, line: DisasmLine, show_bytes: bool = True) -> str:
        """Format a disassembly line as a string.

        Args:
            line: The DisasmLine to format
            show_bytes: Whether to show the raw bytes

        Returns:
            Formatted string
        """
        parts = []

        # Label (if any)
        if line.label:
            parts.append(f"{line.label}:")

        # Address
        addr_str = f"${line.address:06X}"

        # Raw bytes
        if show_bytes:
            bytes_str = " ".join(f"{b:02X}" for b in line.bytes)
            bytes_str = f"{bytes_str:<12}"
        else:
            bytes_str = ""

        # Mnemonic and operand
        if line.operand:
            instr_str = f"{line.mnemonic:<4} {line.operand}"
        else:
            instr_str = line.mnemonic

        # Comment
        if line.comment:
            comment_str = f"; {line.comment}"
        else:
            comment_str = ""

        if line.label:
            return f"{line.label}:\n{addr_str}  {bytes_str}  {instr_str:<20} {comment_str}"
        else:
            return f"{addr_str}  {bytes_str}  {instr_str:<20} {comment_str}"
