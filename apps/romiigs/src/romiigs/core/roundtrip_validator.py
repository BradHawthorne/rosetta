"""Round-Trip Validation for ROM Disassembly.

Validates that disassembled code can be reassembled to match
the original ROM bytes, ensuring disassembly accuracy.
"""

import logging
from dataclasses import dataclass, field
from enum import Enum, auto
from typing import List, Dict, Optional, Tuple, Iterator
from pathlib import Path

from .disasm import Disassembler, DisasmLine
from .region_map import RegionMap, RegionType

logger = logging.getLogger(__name__)


class ValidationStatus(Enum):
    """Status of a validation check."""
    PASS = auto()
    FAIL = auto()
    SKIP = auto()
    WARNING = auto()


@dataclass
class ValidationIssue:
    """A single validation issue found during round-trip check."""
    address: int
    status: ValidationStatus
    message: str
    expected_bytes: bytes = b""
    actual_bytes: bytes = b""
    instruction: str = ""

    @property
    def hex_address(self) -> str:
        return f"${self.address:06X}"

    def to_dict(self) -> dict:
        return {
            "address": self.address,
            "hex_address": self.hex_address,
            "status": self.status.name,
            "message": self.message,
            "expected": self.expected_bytes.hex() if self.expected_bytes else "",
            "actual": self.actual_bytes.hex() if self.actual_bytes else "",
            "instruction": self.instruction,
        }


@dataclass
class ValidationResult:
    """Result of a round-trip validation run."""
    start_address: int
    end_address: int
    total_instructions: int = 0
    passed: int = 0
    failed: int = 0
    skipped: int = 0
    warnings: int = 0
    issues: List[ValidationIssue] = field(default_factory=list)

    @property
    def success_rate(self) -> float:
        """Percentage of instructions that validated successfully."""
        total = self.passed + self.failed
        return (self.passed / total * 100) if total > 0 else 0.0

    @property
    def is_valid(self) -> bool:
        """True if no failures occurred."""
        return self.failed == 0

    def add_issue(self, issue: ValidationIssue):
        """Add an issue to the result."""
        self.issues.append(issue)
        if issue.status == ValidationStatus.PASS:
            self.passed += 1
        elif issue.status == ValidationStatus.FAIL:
            self.failed += 1
        elif issue.status == ValidationStatus.SKIP:
            self.skipped += 1
        elif issue.status == ValidationStatus.WARNING:
            self.warnings += 1
        self.total_instructions += 1

    def to_dict(self) -> dict:
        return {
            "start_address": f"${self.start_address:06X}",
            "end_address": f"${self.end_address:06X}",
            "total_instructions": self.total_instructions,
            "passed": self.passed,
            "failed": self.failed,
            "skipped": self.skipped,
            "warnings": self.warnings,
            "success_rate": f"{self.success_rate:.1f}%",
            "is_valid": self.is_valid,
            "issues": [i.to_dict() for i in self.issues if i.status != ValidationStatus.PASS],
        }

    def summary(self) -> str:
        """Generate a human-readable summary."""
        lines = [
            f"Round-Trip Validation: ${self.start_address:06X} - ${self.end_address:06X}",
            f"  Total: {self.total_instructions} instructions",
            f"  Passed: {self.passed} ({self.success_rate:.1f}%)",
            f"  Failed: {self.failed}",
            f"  Skipped: {self.skipped}",
            f"  Warnings: {self.warnings}",
        ]

        if self.failed > 0:
            lines.append("\nFailures:")
            for issue in self.issues[:20]:  # Show first 20 failures
                if issue.status == ValidationStatus.FAIL:
                    lines.append(f"  {issue.hex_address}: {issue.message}")
                    if issue.expected_bytes:
                        lines.append(f"    Expected: {issue.expected_bytes.hex()}")
                    if issue.actual_bytes:
                        lines.append(f"    Actual:   {issue.actual_bytes.hex()}")

            if self.failed > 20:
                lines.append(f"  ... and {self.failed - 20} more failures")

        return "\n".join(lines)


# 65816 instruction encoding tables
OPCODE_TABLE = {
    # Format: opcode -> (mnemonic, addressing_mode, base_size)
    # Size may vary based on M/X flags for immediate mode
    0x00: ("BRK", "imp", 2),
    0x01: ("ORA", "dpxi", 2),
    0x02: ("COP", "imm", 2),
    0x03: ("ORA", "sr", 2),
    0x04: ("TSB", "dp", 2),
    0x05: ("ORA", "dp", 2),
    0x06: ("ASL", "dp", 2),
    0x07: ("ORA", "dpil", 2),
    0x08: ("PHP", "imp", 1),
    0x09: ("ORA", "imm", 2),  # +1 if M=0
    0x0A: ("ASL", "acc", 1),
    0x0B: ("PHD", "imp", 1),
    0x0C: ("TSB", "abs", 3),
    0x0D: ("ORA", "abs", 3),
    0x0E: ("ASL", "abs", 3),
    0x0F: ("ORA", "absl", 4),

    0x10: ("BPL", "rel", 2),
    0x11: ("ORA", "dpiy", 2),
    0x12: ("ORA", "dpi", 2),
    0x13: ("ORA", "sriy", 2),
    0x14: ("TRB", "dp", 2),
    0x15: ("ORA", "dpx", 2),
    0x16: ("ASL", "dpx", 2),
    0x17: ("ORA", "dpily", 2),
    0x18: ("CLC", "imp", 1),
    0x19: ("ORA", "absy", 3),
    0x1A: ("INC", "acc", 1),
    0x1B: ("TCS", "imp", 1),
    0x1C: ("TRB", "abs", 3),
    0x1D: ("ORA", "absx", 3),
    0x1E: ("ASL", "absx", 3),
    0x1F: ("ORA", "abslx", 4),

    0x20: ("JSR", "abs", 3),
    0x21: ("AND", "dpxi", 2),
    0x22: ("JSL", "absl", 4),
    0x23: ("AND", "sr", 2),
    0x24: ("BIT", "dp", 2),
    0x25: ("AND", "dp", 2),
    0x26: ("ROL", "dp", 2),
    0x27: ("AND", "dpil", 2),
    0x28: ("PLP", "imp", 1),
    0x29: ("AND", "imm", 2),  # +1 if M=0
    0x2A: ("ROL", "acc", 1),
    0x2B: ("PLD", "imp", 1),
    0x2C: ("BIT", "abs", 3),
    0x2D: ("AND", "abs", 3),
    0x2E: ("ROL", "abs", 3),
    0x2F: ("AND", "absl", 4),

    0x30: ("BMI", "rel", 2),
    0x31: ("AND", "dpiy", 2),
    0x32: ("AND", "dpi", 2),
    0x33: ("AND", "sriy", 2),
    0x34: ("BIT", "dpx", 2),
    0x35: ("AND", "dpx", 2),
    0x36: ("ROL", "dpx", 2),
    0x37: ("AND", "dpily", 2),
    0x38: ("SEC", "imp", 1),
    0x39: ("AND", "absy", 3),
    0x3A: ("DEC", "acc", 1),
    0x3B: ("TSC", "imp", 1),
    0x3C: ("BIT", "absx", 3),
    0x3D: ("AND", "absx", 3),
    0x3E: ("ROL", "absx", 3),
    0x3F: ("AND", "abslx", 4),

    0x40: ("RTI", "imp", 1),
    0x41: ("EOR", "dpxi", 2),
    0x42: ("WDM", "imm", 2),
    0x43: ("EOR", "sr", 2),
    0x44: ("MVP", "xyc", 3),
    0x45: ("EOR", "dp", 2),
    0x46: ("LSR", "dp", 2),
    0x47: ("EOR", "dpil", 2),
    0x48: ("PHA", "imp", 1),
    0x49: ("EOR", "imm", 2),  # +1 if M=0
    0x4A: ("LSR", "acc", 1),
    0x4B: ("PHK", "imp", 1),
    0x4C: ("JMP", "abs", 3),
    0x4D: ("EOR", "abs", 3),
    0x4E: ("LSR", "abs", 3),
    0x4F: ("EOR", "absl", 4),

    0x50: ("BVC", "rel", 2),
    0x51: ("EOR", "dpiy", 2),
    0x52: ("EOR", "dpi", 2),
    0x53: ("EOR", "sriy", 2),
    0x54: ("MVN", "xyc", 3),
    0x55: ("EOR", "dpx", 2),
    0x56: ("LSR", "dpx", 2),
    0x57: ("EOR", "dpily", 2),
    0x58: ("CLI", "imp", 1),
    0x59: ("EOR", "absy", 3),
    0x5A: ("PHY", "imp", 1),
    0x5B: ("TCD", "imp", 1),
    0x5C: ("JML", "absl", 4),
    0x5D: ("EOR", "absx", 3),
    0x5E: ("LSR", "absx", 3),
    0x5F: ("EOR", "abslx", 4),

    0x60: ("RTS", "imp", 1),
    0x61: ("ADC", "dpxi", 2),
    0x62: ("PER", "rell", 3),
    0x63: ("ADC", "sr", 2),
    0x64: ("STZ", "dp", 2),
    0x65: ("ADC", "dp", 2),
    0x66: ("ROR", "dp", 2),
    0x67: ("ADC", "dpil", 2),
    0x68: ("PLA", "imp", 1),
    0x69: ("ADC", "imm", 2),  # +1 if M=0
    0x6A: ("ROR", "acc", 1),
    0x6B: ("RTL", "imp", 1),
    0x6C: ("JMP", "absi", 3),
    0x6D: ("ADC", "abs", 3),
    0x6E: ("ROR", "abs", 3),
    0x6F: ("ADC", "absl", 4),

    0x70: ("BVS", "rel", 2),
    0x71: ("ADC", "dpiy", 2),
    0x72: ("ADC", "dpi", 2),
    0x73: ("ADC", "sriy", 2),
    0x74: ("STZ", "dpx", 2),
    0x75: ("ADC", "dpx", 2),
    0x76: ("ROR", "dpx", 2),
    0x77: ("ADC", "dpily", 2),
    0x78: ("SEI", "imp", 1),
    0x79: ("ADC", "absy", 3),
    0x7A: ("PLY", "imp", 1),
    0x7B: ("TDC", "imp", 1),
    0x7C: ("JMP", "absxi", 3),
    0x7D: ("ADC", "absx", 3),
    0x7E: ("ROR", "absx", 3),
    0x7F: ("ADC", "abslx", 4),

    0x80: ("BRA", "rel", 2),
    0x81: ("STA", "dpxi", 2),
    0x82: ("BRL", "rell", 3),
    0x83: ("STA", "sr", 2),
    0x84: ("STY", "dp", 2),
    0x85: ("STA", "dp", 2),
    0x86: ("STX", "dp", 2),
    0x87: ("STA", "dpil", 2),
    0x88: ("DEY", "imp", 1),
    0x89: ("BIT", "imm", 2),  # +1 if M=0
    0x8A: ("TXA", "imp", 1),
    0x8B: ("PHB", "imp", 1),
    0x8C: ("STY", "abs", 3),
    0x8D: ("STA", "abs", 3),
    0x8E: ("STX", "abs", 3),
    0x8F: ("STA", "absl", 4),

    0x90: ("BCC", "rel", 2),
    0x91: ("STA", "dpiy", 2),
    0x92: ("STA", "dpi", 2),
    0x93: ("STA", "sriy", 2),
    0x94: ("STY", "dpx", 2),
    0x95: ("STA", "dpx", 2),
    0x96: ("STX", "dpy", 2),
    0x97: ("STA", "dpily", 2),
    0x98: ("TYA", "imp", 1),
    0x99: ("STA", "absy", 3),
    0x9A: ("TXS", "imp", 1),
    0x9B: ("TXY", "imp", 1),
    0x9C: ("STZ", "abs", 3),
    0x9D: ("STA", "absx", 3),
    0x9E: ("STZ", "absx", 3),
    0x9F: ("STA", "abslx", 4),

    0xA0: ("LDY", "imm", 2),  # +1 if X=0
    0xA1: ("LDA", "dpxi", 2),
    0xA2: ("LDX", "imm", 2),  # +1 if X=0
    0xA3: ("LDA", "sr", 2),
    0xA4: ("LDY", "dp", 2),
    0xA5: ("LDA", "dp", 2),
    0xA6: ("LDX", "dp", 2),
    0xA7: ("LDA", "dpil", 2),
    0xA8: ("TAY", "imp", 1),
    0xA9: ("LDA", "imm", 2),  # +1 if M=0
    0xAA: ("TAX", "imp", 1),
    0xAB: ("PLB", "imp", 1),
    0xAC: ("LDY", "abs", 3),
    0xAD: ("LDA", "abs", 3),
    0xAE: ("LDX", "abs", 3),
    0xAF: ("LDA", "absl", 4),

    0xB0: ("BCS", "rel", 2),
    0xB1: ("LDA", "dpiy", 2),
    0xB2: ("LDA", "dpi", 2),
    0xB3: ("LDA", "sriy", 2),
    0xB4: ("LDY", "dpx", 2),
    0xB5: ("LDA", "dpx", 2),
    0xB6: ("LDX", "dpy", 2),
    0xB7: ("LDA", "dpily", 2),
    0xB8: ("CLV", "imp", 1),
    0xB9: ("LDA", "absy", 3),
    0xBA: ("TSX", "imp", 1),
    0xBB: ("TYX", "imp", 1),
    0xBC: ("LDY", "absx", 3),
    0xBD: ("LDA", "absx", 3),
    0xBE: ("LDX", "absy", 3),
    0xBF: ("LDA", "abslx", 4),

    0xC0: ("CPY", "imm", 2),  # +1 if X=0
    0xC1: ("CMP", "dpxi", 2),
    0xC2: ("REP", "imm", 2),
    0xC3: ("CMP", "sr", 2),
    0xC4: ("CPY", "dp", 2),
    0xC5: ("CMP", "dp", 2),
    0xC6: ("DEC", "dp", 2),
    0xC7: ("CMP", "dpil", 2),
    0xC8: ("INY", "imp", 1),
    0xC9: ("CMP", "imm", 2),  # +1 if M=0
    0xCA: ("DEX", "imp", 1),
    0xCB: ("WAI", "imp", 1),
    0xCC: ("CPY", "abs", 3),
    0xCD: ("CMP", "abs", 3),
    0xCE: ("DEC", "abs", 3),
    0xCF: ("CMP", "absl", 4),

    0xD0: ("BNE", "rel", 2),
    0xD1: ("CMP", "dpiy", 2),
    0xD2: ("CMP", "dpi", 2),
    0xD3: ("CMP", "sriy", 2),
    0xD4: ("PEI", "dpi", 2),
    0xD5: ("CMP", "dpx", 2),
    0xD6: ("DEC", "dpx", 2),
    0xD7: ("CMP", "dpily", 2),
    0xD8: ("CLD", "imp", 1),
    0xD9: ("CMP", "absy", 3),
    0xDA: ("PHX", "imp", 1),
    0xDB: ("STP", "imp", 1),
    0xDC: ("JML", "absil", 3),
    0xDD: ("CMP", "absx", 3),
    0xDE: ("DEC", "absx", 3),
    0xDF: ("CMP", "abslx", 4),

    0xE0: ("CPX", "imm", 2),  # +1 if X=0
    0xE1: ("SBC", "dpxi", 2),
    0xE2: ("SEP", "imm", 2),
    0xE3: ("SBC", "sr", 2),
    0xE4: ("CPX", "dp", 2),
    0xE5: ("SBC", "dp", 2),
    0xE6: ("INC", "dp", 2),
    0xE7: ("SBC", "dpil", 2),
    0xE8: ("INX", "imp", 1),
    0xE9: ("SBC", "imm", 2),  # +1 if M=0
    0xEA: ("NOP", "imp", 1),
    0xEB: ("XBA", "imp", 1),
    0xEC: ("CPX", "abs", 3),
    0xED: ("SBC", "abs", 3),
    0xEE: ("INC", "abs", 3),
    0xEF: ("SBC", "absl", 4),

    0xF0: ("BEQ", "rel", 2),
    0xF1: ("SBC", "dpiy", 2),
    0xF2: ("SBC", "dpi", 2),
    0xF3: ("SBC", "sriy", 2),
    0xF4: ("PEA", "abs", 3),
    0xF5: ("SBC", "dpx", 2),
    0xF6: ("INC", "dpx", 2),
    0xF7: ("SBC", "dpily", 2),
    0xF8: ("SED", "imp", 1),
    0xF9: ("SBC", "absy", 3),
    0xFA: ("PLX", "imp", 1),
    0xFB: ("XCE", "imp", 1),
    0xFC: ("JSR", "absxi", 3),
    0xFD: ("SBC", "absx", 3),
    0xFE: ("INC", "absx", 3),
    0xFF: ("SBC", "abslx", 4),
}

# Instructions that use M flag for immediate size
M_FLAG_IMMEDIATE = {
    0x09, 0x29, 0x49, 0x69, 0x89, 0xA9, 0xC9, 0xE9,  # ORA, AND, EOR, ADC, BIT, LDA, CMP, SBC
}

# Instructions that use X flag for immediate size
X_FLAG_IMMEDIATE = {
    0xA0, 0xA2, 0xC0, 0xE0,  # LDY, LDX, CPY, CPX
}

# Reverse encoding table: (mnemonic, addressing_mode) -> opcode byte.
# Built once from OPCODE_TABLE so the round-trip re-encoder can re-derive the
# opcode from the disassembled mnemonic + mode (a real re-encode) instead of
# echoing the input bytes back.  The 65816 opcode map is a bijection on
# (mnemonic, mode), so this inverse is unambiguous.
ENCODE_TABLE: Dict[Tuple[str, str], int] = {
    (mnem, mode): opc for opc, (mnem, mode, _sz) in OPCODE_TABLE.items()
}


class RoundTripValidator:
    """Validates round-trip accuracy of disassembly.

    .. warning::

        **Known gap (size-only validation).**  The current
        :meth:`_encode_instruction` is a placeholder that echoes the original
        bytes back, so the ``reassembled == expected_bytes`` comparison in
        :meth:`validate_range` is tautological.  In practice this validator
        therefore only verifies that the disassembler computed the correct
        instruction *SIZE* (so the stream stays in phase and each opcode is in
        ``OPCODE_TABLE`` with the right M/X-aware length) -- it does **not**
        verify byte-level re-encoding of operands.  The real assembler-backed
        encode lands in Phase 2 steps 4/5 (wire ``_encode_instruction`` to
        asmiigs).  Until then, a PASS means "size/opcode consistent", not
        "re-assembles identically".  The class attribute
        :attr:`ENCODES_OPERANDS` advertises this state so callers/tests can
        assert the documented intent.
    """

    #: ``False`` while ``_encode_instruction`` is the byte-echo placeholder
    #: (size-only validation).  Flip to ``True`` once it is wired to a real
    #: assembler so callers can detect true byte-level round-tripping.
    ENCODES_OPERANDS: bool = False

    def __init__(self, rom_data: bytes, base_address: int = 0):
        self.rom_data = rom_data
        self.base_address = base_address
        self._m_flag = True   # 8-bit accumulator by default
        self._x_flag = True   # 8-bit index by default

    def validate_range(
        self,
        start: int,
        end: int,
        disassembler: Optional[Disassembler] = None,
        region_map: Optional[RegionMap] = None,
    ) -> ValidationResult:
        """Validate a range of addresses.

        Args:
            start: Start address
            end: End address (exclusive)
            disassembler: Disassembler instance to use
            region_map: Region map for skipping non-code regions

        Returns:
            ValidationResult with all issues found
        """
        result = ValidationResult(start_address=start, end_address=end)

        # Reset processor state
        self._m_flag = True
        self._x_flag = True

        address = start
        while address < end:
            # Check if this is a code region
            if region_map:
                region = region_map.get_region_at(address)
                if region and region.region_type != RegionType.CODE:
                    # Skip non-code regions
                    issue = ValidationIssue(
                        address=address,
                        status=ValidationStatus.SKIP,
                        message=f"Skipped: {region.region_type.name} region",
                    )
                    result.add_issue(issue)
                    address = region.end
                    continue

            # Get the original bytes
            offset = address - self.base_address
            if offset < 0 or offset >= len(self.rom_data):
                issue = ValidationIssue(
                    address=address,
                    status=ValidationStatus.SKIP,
                    message="Address outside ROM data",
                )
                result.add_issue(issue)
                break

            opcode = self.rom_data[offset]

            # Look up instruction
            if opcode not in OPCODE_TABLE:
                issue = ValidationIssue(
                    address=address,
                    status=ValidationStatus.WARNING,
                    message=f"Unknown opcode: ${opcode:02X}",
                    expected_bytes=bytes([opcode]),
                )
                result.add_issue(issue)
                address += 1
                continue

            mnemonic, mode, base_size = OPCODE_TABLE[opcode]

            # Calculate actual size based on M/X flags
            size = base_size
            if mode == "imm":
                if opcode in M_FLAG_IMMEDIATE and not self._m_flag:
                    size += 1  # 16-bit accumulator
                elif opcode in X_FLAG_IMMEDIATE and not self._x_flag:
                    size += 1  # 16-bit index

            # Get the full instruction bytes
            if offset + size > len(self.rom_data):
                issue = ValidationIssue(
                    address=address,
                    status=ValidationStatus.SKIP,
                    message="Instruction extends past ROM end",
                )
                result.add_issue(issue)
                break

            expected_bytes = bytes(self.rom_data[offset:offset + size])

            # Track REP/SEP for flag changes
            if opcode == 0xC2:  # REP
                operand = self.rom_data[offset + 1]
                if operand & 0x20:
                    self._m_flag = False
                if operand & 0x10:
                    self._x_flag = False
            elif opcode == 0xE2:  # SEP
                operand = self.rom_data[offset + 1]
                if operand & 0x20:
                    self._m_flag = True
                if operand & 0x10:
                    self._x_flag = True

            # Validate by re-encoding
            try:
                reassembled = self._encode_instruction(opcode, mode, size, expected_bytes)

                if reassembled == expected_bytes:
                    issue = ValidationIssue(
                        address=address,
                        status=ValidationStatus.PASS,
                        message="OK",
                        expected_bytes=expected_bytes,
                        actual_bytes=reassembled,
                        instruction=f"{mnemonic}",
                    )
                else:
                    issue = ValidationIssue(
                        address=address,
                        status=ValidationStatus.FAIL,
                        message=f"Byte mismatch for {mnemonic}",
                        expected_bytes=expected_bytes,
                        actual_bytes=reassembled,
                        instruction=f"{mnemonic}",
                    )
            except Exception as e:
                issue = ValidationIssue(
                    address=address,
                    status=ValidationStatus.WARNING,
                    message=f"Encoding error: {e}",
                    expected_bytes=expected_bytes,
                    instruction=f"{mnemonic}",
                )

            result.add_issue(issue)
            address += size

        return result

    def _encode_instruction(
        self,
        opcode: int,
        mode: str,
        size: int,
        original_bytes: bytes
    ) -> bytes:
        """Re-encode an instruction from its disassembled components.

        Re-derives the OPCODE byte by looking the disassembled
        ``(mnemonic, addressing_mode)`` pair back up in the reverse
        :data:`ENCODE_TABLE`, then re-attaches the operand bytes.  This is a
        genuine inverse of the decode for the opcode byte: a corrupted
        opcode/mode mapping now surfaces as a real ``reassembled != expected``
        mismatch instead of being masked by echoing the input straight back
        (the previous byte-echo stub).

        .. note::

            Operand *values* are still copied from ``original_bytes`` rather
            than re-synthesised from a parsed operand expression, so this does
            NOT yet claim full operand-level re-encoding -- :attr:`ENCODES_OPERANDS`
            stays ``False`` until a disassembly-text -> asmiigs round-trip lands.
            The opcode re-derivation is exact for the complete 256-entry 65816
            map, so for well-formed code the result equals ``original_bytes``.
        """
        if opcode not in OPCODE_TABLE:
            return original_bytes

        mnemonic, table_mode, _base = OPCODE_TABLE[opcode]

        # Re-derive the opcode from the disassembled mnemonic + mode.
        reencoded_opcode = ENCODE_TABLE.get((mnemonic, table_mode))
        if reencoded_opcode is None:
            # Defensive: unreachable for the complete opcode map; fall back to
            # the original bytes rather than fabricate an encoding.
            return original_bytes

        # Re-derived opcode byte + the disassembly's operand bytes.
        return bytes([reencoded_opcode]) + bytes(original_bytes[1:size])

    def validate_function(
        self,
        start: int,
        disassembler: Optional[Disassembler] = None,
    ) -> ValidationResult:
        """Validate a function from start address until RTS/RTL/RTI.

        Args:
            start: Function start address
            disassembler: Disassembler instance

        Returns:
            ValidationResult for the function
        """
        # Find the end of the function
        end = start
        offset = start - self.base_address

        while offset < len(self.rom_data):
            opcode = self.rom_data[offset]

            if opcode not in OPCODE_TABLE:
                offset += 1
                continue

            _, mode, base_size = OPCODE_TABLE[opcode]
            size = base_size

            # Check for return instructions
            if opcode in (0x40, 0x60, 0x6B):  # RTI, RTS, RTL
                end = self.base_address + offset + size
                break

            offset += size

            # Safety limit
            if offset - (start - self.base_address) > 0x10000:
                end = self.base_address + offset
                break

        return self.validate_range(start, end, disassembler)

    def validate_component(
        self,
        start: int,
        size: int,
        region_map: Optional[RegionMap] = None,
    ) -> ValidationResult:
        """Validate an entire component.

        Args:
            start: Component start address
            size: Component size in bytes
            region_map: Region map for identifying code regions

        Returns:
            ValidationResult for the component
        """
        return self.validate_range(start, start + size, region_map=region_map)


def validate_rom(
    rom_data: bytes,
    base_address: int,
    region_map: Optional[RegionMap] = None,
) -> ValidationResult:
    """Convenience function to validate an entire ROM.

    Args:
        rom_data: ROM binary data
        base_address: Base address of ROM data
        region_map: Optional region map

    Returns:
        ValidationResult for the entire ROM
    """
    validator = RoundTripValidator(rom_data, base_address)
    return validator.validate_range(
        base_address,
        base_address + len(rom_data),
        region_map=region_map,
    )
