"""Comprehensive unit tests for the 65816 disassembler module."""

import pytest
from romiigs.core.disasm import (
    AddressMode, Opcode, OPCODES, get_operand_size,
    DisasmLine, Disassembler,
)


class TestAddressMode:
    """Tests for AddressMode enum completeness."""

    def test_all_modes_defined(self):
        """Verify all expected addressing modes exist."""
        expected_modes = [
            "IMPLIED", "ACCUMULATOR", "IMMEDIATE_8", "IMMEDIATE_16",
            "IMMEDIATE_M", "IMMEDIATE_X", "DIRECT", "DIRECT_X", "DIRECT_Y",
            "DIRECT_INDIRECT", "DIRECT_X_INDIRECT", "DIRECT_INDIRECT_Y",
            "DIRECT_INDIRECT_LONG", "DIRECT_INDIRECT_LONG_Y",
            "ABSOLUTE", "ABSOLUTE_X", "ABSOLUTE_Y", "ABSOLUTE_INDIRECT",
            "ABSOLUTE_X_INDIRECT", "ABSOLUTE_LONG", "ABSOLUTE_LONG_X",
            "ABSOLUTE_INDIRECT_LONG", "RELATIVE_8", "RELATIVE_16",
            "STACK_RELATIVE", "STACK_RELATIVE_INDIRECT_Y", "BLOCK_MOVE",
        ]
        for mode_name in expected_modes:
            assert hasattr(AddressMode, mode_name), f"Missing mode: {mode_name}"

    def test_enum_values_unique(self):
        """Verify all enum values are unique."""
        values = [m.value for m in AddressMode]
        assert len(values) == len(set(values)), "Duplicate AddressMode values"


class TestOpcodeTable:
    """Tests for the 65816 opcode table."""

    def test_table_has_256_entries(self):
        """Verify all 256 opcodes are defined."""
        assert len(OPCODES) == 256

    def test_all_opcodes_0_to_255(self):
        """Verify opcodes 0x00 through 0xFF are present."""
        for i in range(256):
            assert i in OPCODES, f"Missing opcode ${i:02X}"

    def test_opcode_structure(self):
        """Verify each opcode has required fields."""
        for code, opcode in OPCODES.items():
            assert isinstance(opcode.mnemonic, str)
            assert len(opcode.mnemonic) >= 2
            assert isinstance(opcode.mode, AddressMode)
            assert isinstance(opcode.cycles, int)

    def test_common_opcodes(self):
        """Verify common opcodes are correctly defined."""
        assert OPCODES[0x00].mnemonic == "BRK"
        assert OPCODES[0x18].mnemonic == "CLC"
        assert OPCODES[0x20].mnemonic == "JSR"
        assert OPCODES[0x22].mnemonic == "JSL"
        assert OPCODES[0x38].mnemonic == "SEC"
        assert OPCODES[0x4C].mnemonic == "JMP"
        assert OPCODES[0x5C].mnemonic == "JML"
        assert OPCODES[0x60].mnemonic == "RTS"
        assert OPCODES[0x6B].mnemonic == "RTL"
        assert OPCODES[0xA9].mnemonic == "LDA"
        assert OPCODES[0xC2].mnemonic == "REP"
        assert OPCODES[0xE2].mnemonic == "SEP"
        assert OPCODES[0xEA].mnemonic == "NOP"
        assert OPCODES[0xFB].mnemonic == "XCE"

    def test_addressing_modes_correct(self):
        """Verify addressing modes are correctly assigned."""
        assert OPCODES[0xEA].mode == AddressMode.IMPLIED  # NOP
        assert OPCODES[0x0A].mode == AddressMode.ACCUMULATOR  # ASL A
        assert OPCODES[0xA9].mode == AddressMode.IMMEDIATE_M  # LDA #
        assert OPCODES[0xA2].mode == AddressMode.IMMEDIATE_X  # LDX #
        assert OPCODES[0xA5].mode == AddressMode.DIRECT  # LDA dp
        assert OPCODES[0xB5].mode == AddressMode.DIRECT_X  # LDA dp,X
        assert OPCODES[0x4C].mode == AddressMode.ABSOLUTE  # JMP abs
        assert OPCODES[0xAF].mode == AddressMode.ABSOLUTE_LONG  # LDA long
        assert OPCODES[0x80].mode == AddressMode.RELATIVE_8  # BRA
        assert OPCODES[0x82].mode == AddressMode.RELATIVE_16  # BRL
        assert OPCODES[0x44].mode == AddressMode.BLOCK_MOVE  # MVP


class TestGetOperandSize:
    """Tests for get_operand_size function."""

    def test_implied_has_no_operand(self):
        assert get_operand_size(AddressMode.IMPLIED) == 0

    def test_accumulator_has_no_operand(self):
        assert get_operand_size(AddressMode.ACCUMULATOR) == 0

    def test_immediate_8_has_1_byte(self):
        assert get_operand_size(AddressMode.IMMEDIATE_8) == 1

    def test_immediate_16_has_2_bytes(self):
        assert get_operand_size(AddressMode.IMMEDIATE_16) == 2

    def test_immediate_m_depends_on_flag(self):
        assert get_operand_size(AddressMode.IMMEDIATE_M, m_flag=True) == 1
        assert get_operand_size(AddressMode.IMMEDIATE_M, m_flag=False) == 2

    def test_immediate_x_depends_on_flag(self):
        assert get_operand_size(AddressMode.IMMEDIATE_X, x_flag=True) == 1
        assert get_operand_size(AddressMode.IMMEDIATE_X, x_flag=False) == 2

    def test_direct_modes_have_1_byte(self):
        assert get_operand_size(AddressMode.DIRECT) == 1
        assert get_operand_size(AddressMode.DIRECT_X) == 1
        assert get_operand_size(AddressMode.DIRECT_Y) == 1
        assert get_operand_size(AddressMode.DIRECT_INDIRECT) == 1
        assert get_operand_size(AddressMode.DIRECT_X_INDIRECT) == 1
        assert get_operand_size(AddressMode.DIRECT_INDIRECT_Y) == 1
        assert get_operand_size(AddressMode.DIRECT_INDIRECT_LONG) == 1
        assert get_operand_size(AddressMode.DIRECT_INDIRECT_LONG_Y) == 1

    def test_absolute_modes_have_2_bytes(self):
        assert get_operand_size(AddressMode.ABSOLUTE) == 2
        assert get_operand_size(AddressMode.ABSOLUTE_X) == 2
        assert get_operand_size(AddressMode.ABSOLUTE_Y) == 2
        assert get_operand_size(AddressMode.ABSOLUTE_INDIRECT) == 2
        assert get_operand_size(AddressMode.ABSOLUTE_X_INDIRECT) == 2
        assert get_operand_size(AddressMode.ABSOLUTE_INDIRECT_LONG) == 2

    def test_long_modes_have_3_bytes(self):
        assert get_operand_size(AddressMode.ABSOLUTE_LONG) == 3
        assert get_operand_size(AddressMode.ABSOLUTE_LONG_X) == 3

    def test_relative_8_has_1_byte(self):
        assert get_operand_size(AddressMode.RELATIVE_8) == 1

    def test_relative_16_has_2_bytes(self):
        assert get_operand_size(AddressMode.RELATIVE_16) == 2

    def test_stack_relative_has_1_byte(self):
        assert get_operand_size(AddressMode.STACK_RELATIVE) == 1
        assert get_operand_size(AddressMode.STACK_RELATIVE_INDIRECT_Y) == 1

    def test_block_move_has_2_bytes(self):
        assert get_operand_size(AddressMode.BLOCK_MOVE) == 2


class TestDisasmLine:
    """Tests for DisasmLine dataclass."""

    def test_default_values(self):
        line = DisasmLine(
            address=0x1000,
            bytes=b'\xEA',
            mnemonic="NOP",
            operand="",
        )
        assert line.comment == ""
        assert line.label == ""
        assert line.is_branch_target is False
        assert line.branch_target is None
        assert line.is_data is False
        assert line.data_directive == ""
        assert line.comment_source == ""

    def test_full_initialization(self):
        line = DisasmLine(
            address=0x1000,
            bytes=b'\xA9\x42',
            mnemonic="LDA",
            operand="#$42",
            comment="Load value",
            label="START",
            is_branch_target=True,
            branch_target=None,
            is_data=False,
            data_directive="",
            comment_source="ai",
        )
        assert line.address == 0x1000
        assert line.bytes == b'\xA9\x42'
        assert line.mnemonic == "LDA"
        assert line.operand == "#$42"
        assert line.comment == "Load value"
        assert line.label == "START"
        assert line.is_branch_target is True
        assert line.comment_source == "ai"


class TestDisassemblerInit:
    """Tests for Disassembler initialization."""

    def test_default_flags(self):
        disasm = Disassembler()
        assert disasm.m_flag is True  # 8-bit accumulator
        assert disasm.x_flag is True  # 8-bit index
        assert disasm.e_flag is True  # Emulation mode

    def test_empty_symbols(self):
        disasm = Disassembler()
        assert disasm.symbols == {}
        assert disasm.comments == {}
        assert disasm.comment_sources == {}
        assert disasm.branch_targets == set()


class TestSetSymbol:
    """Tests for Disassembler.set_symbol()."""

    def test_add_symbol(self):
        disasm = Disassembler()
        disasm.set_symbol(0xFF0000, "RESET")
        assert disasm.symbols[0xFF0000] == "RESET"

    def test_multiple_symbols(self):
        disasm = Disassembler()
        disasm.set_symbol(0xFF0000, "RESET")
        disasm.set_symbol(0xFF0010, "START")
        assert len(disasm.symbols) == 2
        assert disasm.symbols[0xFF0010] == "START"

    def test_overwrite_symbol(self):
        disasm = Disassembler()
        disasm.set_symbol(0xFF0000, "OLD")
        disasm.set_symbol(0xFF0000, "NEW")
        assert disasm.symbols[0xFF0000] == "NEW"


class TestSetComment:
    """Tests for Disassembler.set_comment()."""

    def test_add_comment(self):
        disasm = Disassembler()
        disasm.set_comment(0xFF0000, "Reset vector")
        assert disasm.comments[0xFF0000] == "Reset vector"

    def test_comment_with_source(self):
        disasm = Disassembler()
        disasm.set_comment(0xFF0000, "AI comment", source="ai")
        assert disasm.comments[0xFF0000] == "AI comment"
        assert disasm.comment_sources[0xFF0000] == "ai"

    def test_comment_without_source(self):
        disasm = Disassembler()
        disasm.set_comment(0xFF0000, "No source")
        assert disasm.comments[0xFF0000] == "No source"
        assert 0xFF0000 not in disasm.comment_sources


class TestDisassembleInstruction:
    """Tests for Disassembler.disassemble_instruction()."""

    def test_implied_nop(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xEA', 0x1000)
        assert line.mnemonic == "NOP"
        assert line.operand == ""
        assert line.bytes == b'\xEA'
        assert line.address == 0x1000

    def test_accumulator_mode(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x0A', 0x1000)  # ASL A
        assert line.mnemonic == "ASL"
        assert line.operand == "A"

    def test_immediate_8bit(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xA9\x42', 0x1000)  # LDA #$42
        assert line.mnemonic == "LDA"
        assert line.operand == "#$42"

    def test_immediate_16bit_with_m_flag_clear(self):
        disasm = Disassembler()
        disasm.m_flag = False
        line = disasm.disassemble_instruction(b'\xA9\x34\x12', 0x1000)  # LDA #$1234
        assert line.mnemonic == "LDA"
        assert line.operand == "#$1234"

    def test_direct_page(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xA5\x80', 0x1000)  # LDA $80
        assert line.mnemonic == "LDA"
        assert line.operand == "$80"

    def test_direct_page_x(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xB5\x80', 0x1000)  # LDA $80,X
        assert line.mnemonic == "LDA"
        assert line.operand == "$80,X"

    def test_direct_page_y(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xB6\x80', 0x1000)  # LDX $80,Y
        assert line.mnemonic == "LDX"
        assert line.operand == "$80,Y"

    def test_direct_indirect(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xB2\x80', 0x1000)  # LDA ($80)
        assert line.mnemonic == "LDA"
        assert line.operand == "($80)"

    def test_direct_x_indirect(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xA1\x80', 0x1000)  # LDA ($80,X)
        assert line.mnemonic == "LDA"
        assert line.operand == "($80,X)"

    def test_direct_indirect_y(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xB1\x80', 0x1000)  # LDA ($80),Y
        assert line.mnemonic == "LDA"
        assert line.operand == "($80),Y"

    def test_direct_indirect_long(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xA7\x80', 0x1000)  # LDA [$80]
        assert line.mnemonic == "LDA"
        assert line.operand == "[$80]"

    def test_direct_indirect_long_y(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xB7\x80', 0x1000)  # LDA [$80],Y
        assert line.mnemonic == "LDA"
        assert line.operand == "[$80],Y"

    def test_absolute(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xAD\x34\x12', 0x1000)  # LDA $1234
        assert line.mnemonic == "LDA"
        assert line.operand == "$1234"

    def test_absolute_x(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xBD\x34\x12', 0x1000)  # LDA $1234,X
        assert line.mnemonic == "LDA"
        assert line.operand == "$1234,X"

    def test_absolute_y(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xB9\x34\x12', 0x1000)  # LDA $1234,Y
        assert line.mnemonic == "LDA"
        assert line.operand == "$1234,Y"

    def test_absolute_indirect(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x6C\x34\x12', 0x1000)  # JMP ($1234)
        assert line.mnemonic == "JMP"
        assert line.operand == "($1234)"

    def test_absolute_x_indirect(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x7C\x34\x12', 0x1000)  # JMP ($1234,X)
        assert line.mnemonic == "JMP"
        assert line.operand == "($1234,X)"

    def test_absolute_long(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xAF\x56\x34\x12', 0x1000)  # LDA $123456
        assert line.mnemonic == "LDA"
        assert line.operand == "$123456"

    def test_absolute_long_x(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xBF\x56\x34\x12', 0x1000)  # LDA $123456,X
        assert line.mnemonic == "LDA"
        assert line.operand == "$123456,X"

    def test_absolute_indirect_long(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xDC\x34\x12', 0x1000)  # JML [$1234]
        assert line.mnemonic == "JML"
        assert line.operand == "[$1234]"

    def test_stack_relative(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xA3\x05', 0x1000)  # LDA $05,S
        assert line.mnemonic == "LDA"
        assert line.operand == "$05,S"

    def test_stack_relative_indirect_y(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xB3\x05', 0x1000)  # LDA ($05,S),Y
        assert line.mnemonic == "LDA"
        assert line.operand == "($05,S),Y"

    def test_block_move_mvn(self):
        # Machine bytes are opcode, destbank(0x00), srcbank(0x01); assembler
        # syntax is MVN src,dest -> "$01,$00" so it re-assembles to the same bytes.
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x54\x00\x01', 0x1000)
        assert line.mnemonic == "MVN"
        assert line.operand == "$01,$00"

    def test_block_move_mvp(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x44\x00\x01', 0x1000)
        assert line.mnemonic == "MVP"
        assert line.operand == "$01,$00"

    def test_block_move_operand_order_distinct_banks(self):
        # dest=0x02, src=0x07 in machine order -> assembler "src,dest" = "$07,$02"
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x54\x02\x07', 0x1000)
        assert line.operand == "$07,$02"


class TestBranchInstructions:
    """Tests for branch instruction disassembly."""

    def test_relative_8_forward(self):
        disasm = Disassembler()
        # BRA +$10 (branch forward 16 bytes from end of instruction)
        line = disasm.disassemble_instruction(b'\x80\x10', 0x1000)
        assert line.mnemonic == "BRA"
        assert line.branch_target == 0x1012  # 0x1000 + 2 + 0x10
        assert 0x1012 in disasm.branch_targets

    def test_relative_8_backward(self):
        disasm = Disassembler()
        # BRA -$10 (branch backward 16 bytes)
        line = disasm.disassemble_instruction(b'\x80\xF0', 0x1000)  # -16 = 0xF0
        assert line.mnemonic == "BRA"
        assert line.branch_target == 0x0FF2  # 0x1000 + 2 - 16

    def test_relative_16_forward(self):
        disasm = Disassembler()
        # BRL +$0100 (branch forward 256 bytes)
        line = disasm.disassemble_instruction(b'\x82\x00\x01', 0x1000)
        assert line.mnemonic == "BRL"
        assert line.branch_target == 0x1103  # 0x1000 + 3 + 0x0100

    def test_relative_16_backward(self):
        disasm = Disassembler()
        # BRL -$0100 (branch backward 256 bytes)
        line = disasm.disassemble_instruction(b'\x82\x00\xFF', 0x1000)  # -256 = 0xFF00
        assert line.mnemonic == "BRL"
        # 0xFF00 as signed is -256
        assert line.branch_target == 0x0F03  # 0x1000 + 3 - 256

    def test_beq_branch(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xF0\x08', 0x1000)  # BEQ +8
        assert line.mnemonic == "BEQ"
        assert line.branch_target == 0x100A

    def test_bne_branch(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xD0\x08', 0x1000)  # BNE +8
        assert line.mnemonic == "BNE"
        assert line.branch_target == 0x100A

    def test_branch_target_with_symbol(self):
        disasm = Disassembler()
        disasm.set_symbol(0x100A, "TARGET")
        line = disasm.disassemble_instruction(b'\xF0\x08', 0x1000)  # BEQ +8
        assert line.operand == "TARGET"
        assert line.branch_target == 0x100A


class TestJumpCallInstructions:
    """Tests for JMP/JSR/JML/JSL instructions."""

    def test_jmp_absolute(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x4C\x00\x20', 0x1000)  # JMP $2000
        assert line.mnemonic == "JMP"
        assert line.operand == "$2000"
        assert line.branch_target == 0x2000

    def test_jsr_absolute(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x20\x00\x20', 0x1000)  # JSR $2000
        assert line.mnemonic == "JSR"
        assert line.operand == "$2000"
        assert line.branch_target == 0x2000

    def test_jml_absolute_long(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x5C\x00\x00\xFC', 0x1000)  # JML $FC0000
        assert line.mnemonic == "JML"
        assert line.operand == "$FC0000"
        assert line.branch_target == 0xFC0000

    def test_jsl_absolute_long(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x22\x00\x10\xE1', 0x1000)  # JSL $E11000
        assert line.mnemonic == "JSL"
        assert line.operand == "$E11000"
        assert line.branch_target == 0xE11000

    def test_jmp_with_symbol(self):
        disasm = Disassembler()
        disasm.set_symbol(0x2000, "SUBROUTINE")
        line = disasm.disassemble_instruction(b'\x4C\x00\x20', 0x1000)  # JMP $2000
        assert line.operand == "SUBROUTINE"
        assert line.branch_target == 0x2000


class TestFlagTracking:
    """Tests for REP/SEP/XCE flag tracking."""

    def test_rep_clears_m_flag(self):
        disasm = Disassembler()
        assert disasm.m_flag is True
        disasm.disassemble_instruction(b'\xC2\x20', 0x1000)  # REP #$20
        assert disasm.m_flag is False

    def test_rep_clears_x_flag(self):
        disasm = Disassembler()
        assert disasm.x_flag is True
        disasm.disassemble_instruction(b'\xC2\x10', 0x1000)  # REP #$10
        assert disasm.x_flag is False

    def test_rep_clears_both_flags(self):
        disasm = Disassembler()
        disasm.disassemble_instruction(b'\xC2\x30', 0x1000)  # REP #$30
        assert disasm.m_flag is False
        assert disasm.x_flag is False

    def test_sep_sets_m_flag(self):
        disasm = Disassembler()
        disasm.m_flag = False
        disasm.disassemble_instruction(b'\xE2\x20', 0x1000)  # SEP #$20
        assert disasm.m_flag is True

    def test_sep_sets_x_flag(self):
        disasm = Disassembler()
        disasm.x_flag = False
        disasm.disassemble_instruction(b'\xE2\x10', 0x1000)  # SEP #$10
        assert disasm.x_flag is True

    def test_sep_sets_both_flags(self):
        disasm = Disassembler()
        disasm.m_flag = False
        disasm.x_flag = False
        disasm.disassemble_instruction(b'\xE2\x30', 0x1000)  # SEP #$30
        assert disasm.m_flag is True
        assert disasm.x_flag is True

    def test_xce_toggles_emulation(self):
        disasm = Disassembler()
        assert disasm.e_flag is True
        disasm.disassemble_instruction(b'\xFB', 0x1000)  # XCE
        assert disasm.e_flag is False

    def test_xce_entering_emulation_sets_flags(self):
        disasm = Disassembler()
        disasm.e_flag = False
        disasm.m_flag = False
        disasm.x_flag = False
        disasm.disassemble_instruction(b'\xFB', 0x1000)  # XCE
        assert disasm.e_flag is True
        assert disasm.m_flag is True  # Forced to 8-bit in emulation
        assert disasm.x_flag is True

    def test_flag_tracking_affects_immediate_size(self):
        disasm = Disassembler()
        # Initially 8-bit mode
        line1 = disasm.disassemble_instruction(b'\xA9\x42', 0x1000)  # LDA #$42
        assert line1.operand == "#$42"

        # Switch to 16-bit mode
        disasm.disassemble_instruction(b'\xC2\x30', 0x1002)  # REP #$30

        # Now LDA should be 16-bit
        line2 = disasm.disassemble_instruction(b'\xA9\x34\x12', 0x1004)  # LDA #$1234
        assert line2.operand == "#$1234"


class TestDisassembleRange:
    """Tests for disassemble_range method."""

    def test_single_instruction(self):
        disasm = Disassembler()
        lines = disasm.disassemble_range(b'\xEA', 0x1000)
        assert len(lines) == 1
        assert lines[0].mnemonic == "NOP"

    def test_multiple_instructions(self):
        disasm = Disassembler()
        # NOP, NOP, RTS
        lines = disasm.disassemble_range(b'\xEA\xEA\x60', 0x1000)
        assert len(lines) == 3
        assert lines[0].mnemonic == "NOP"
        assert lines[1].mnemonic == "NOP"
        assert lines[2].mnemonic == "RTS"

    def test_address_progression(self):
        disasm = Disassembler()
        lines = disasm.disassemble_range(b'\xEA\xA9\x42\x60', 0x1000)
        assert lines[0].address == 0x1000  # NOP (1 byte)
        assert lines[1].address == 0x1001  # LDA #$42 (2 bytes)
        assert lines[2].address == 0x1003  # RTS (1 byte)

    def test_end_address_limit(self):
        disasm = Disassembler()
        lines = disasm.disassemble_range(b'\xEA\xEA\xEA\xEA', 0x1000, end_address=0x1002)
        assert len(lines) == 2
        assert lines[0].address == 0x1000
        assert lines[1].address == 0x1001

    def test_flag_tracking_across_range(self):
        disasm = Disassembler()
        # REP #$30 (3 bytes), LDA #$1234 (3 bytes), SEP #$30 (3 bytes), LDA #$42 (2 bytes)
        data = b'\xC2\x30\xA9\x34\x12\xE2\x30\xA9\x42'
        lines = disasm.disassemble_range(data, 0x1000)

        # REP #$30
        assert lines[0].mnemonic == "REP"

        # After REP, accumulator is 16-bit
        assert lines[1].mnemonic == "LDA"
        assert lines[1].operand == "#$1234"

        # SEP #$30
        assert lines[2].mnemonic == "SEP"

        # After SEP, accumulator is 8-bit
        assert lines[3].mnemonic == "LDA"
        assert lines[3].operand == "#$42"


class TestEdgeCases:
    """Tests for edge cases and error handling."""

    def test_empty_data(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'', 0x1000)
        assert line.mnemonic == "???"
        assert "No data" in line.comment

    def test_incomplete_instruction(self):
        disasm = Disassembler()
        # LDA $xxxx needs 3 bytes, but only 2 provided
        line = disasm.disassemble_instruction(b'\xAD\x34', 0x1000)
        assert line.mnemonic == "???"
        assert "Incomplete" in line.comment

    def test_symbol_in_comment_source(self):
        disasm = Disassembler()
        disasm.set_comment(0x1000, "Test comment", source="listing")
        line = disasm.disassemble_instruction(b'\xEA', 0x1000)
        assert line.comment == "Test comment"
        assert line.comment_source == "listing"

    def test_branch_target_tracking(self):
        disasm = Disassembler()
        # Disassemble a branch instruction
        disasm.disassemble_instruction(b'\x80\x10', 0x1000)  # BRA +16
        assert 0x1012 in disasm.branch_targets

        # Disassemble the target location
        line = disasm.disassemble_instruction(b'\xEA', 0x1012)
        assert line.is_branch_target is True


class TestSymbolResolution:
    """Tests for symbol resolution in operands."""

    def test_absolute_symbol_resolution_in_operand(self):
        """Absolute addressing resolves symbols in operand but not branch_target."""
        disasm = Disassembler()
        disasm.set_symbol(0x1234, "DATA")
        line = disasm.disassemble_instruction(b'\xAD\x34\x12', 0x1000)  # LDA $1234
        # Symbol IS resolved in operand for non-branch instructions
        assert line.operand == "DATA"
        # But branch_target is None for non-branch instructions
        assert line.branch_target is None

    def test_jmp_symbol_resolution(self):
        disasm = Disassembler()
        disasm.set_symbol(0x2000, "TARGET")
        line = disasm.disassemble_instruction(b'\x4C\x00\x20', 0x1000)  # JMP $2000
        assert line.operand == "TARGET"

    def test_jsl_symbol_resolution(self):
        disasm = Disassembler()
        disasm.set_symbol(0xE10000, "TOOLBOX")
        line = disasm.disassemble_instruction(b'\x22\x00\x00\xE1', 0x1000)  # JSL $E10000
        assert line.operand == "TOOLBOX"

    def test_branch_symbol_resolution(self):
        disasm = Disassembler()
        disasm.set_symbol(0x1012, "LOOP")
        line = disasm.disassemble_instruction(b'\x80\x10', 0x1000)  # BRA +16
        assert line.operand == "LOOP"


class TestSpecialInstructions:
    """Tests for special 65816 instructions."""

    def test_brk_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x00\x00', 0x1000)  # BRK #$00
        assert line.mnemonic == "BRK"

    def test_cop_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x02\x00', 0x1000)  # COP #$00
        assert line.mnemonic == "COP"

    def test_wdm_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x42\x00', 0x1000)  # WDM #$00
        assert line.mnemonic == "WDM"

    def test_stp_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xDB', 0x1000)  # STP
        assert line.mnemonic == "STP"

    def test_wai_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xCB', 0x1000)  # WAI
        assert line.mnemonic == "WAI"

    def test_xba_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xEB', 0x1000)  # XBA
        assert line.mnemonic == "XBA"

    def test_per_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x62\x00\x01', 0x1000)  # PER $0100
        assert line.mnemonic == "PER"
        assert line.branch_target is not None

    def test_pea_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xF4\x34\x12', 0x1000)  # PEA $1234
        assert line.mnemonic == "PEA"
        assert "$1234" in line.operand

    def test_pei_instruction(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xD4\x80', 0x1000)  # PEI $80
        assert line.mnemonic == "PEI"


class TestRegisterInstructions:
    """Tests for register manipulation instructions."""

    def test_transfer_instructions(self):
        disasm = Disassembler()
        transfers = [
            (b'\x8A', "TXA"), (b'\x98', "TYA"), (b'\xA8', "TAY"),
            (b'\xAA', "TAX"), (b'\xBA', "TSX"), (b'\x9A', "TXS"),
            (b'\x9B', "TXY"), (b'\xBB', "TYX"),
        ]
        for data, expected in transfers:
            line = disasm.disassemble_instruction(data, 0x1000)
            assert line.mnemonic == expected

    def test_65816_transfer_instructions(self):
        disasm = Disassembler()
        transfers = [
            (b'\x1B', "TCS"), (b'\x3B', "TSC"), (b'\x5B', "TCD"), (b'\x7B', "TDC"),
        ]
        for data, expected in transfers:
            line = disasm.disassemble_instruction(data, 0x1000)
            assert line.mnemonic == expected

    def test_push_instructions(self):
        disasm = Disassembler()
        pushes = [
            (b'\x48', "PHA"), (b'\x08', "PHP"), (b'\xDA', "PHX"), (b'\x5A', "PHY"),
            (b'\x8B', "PHB"), (b'\x0B', "PHD"), (b'\x4B', "PHK"),
        ]
        for data, expected in pushes:
            line = disasm.disassemble_instruction(data, 0x1000)
            assert line.mnemonic == expected

    def test_pull_instructions(self):
        disasm = Disassembler()
        pulls = [
            (b'\x68', "PLA"), (b'\x28', "PLP"), (b'\xFA', "PLX"), (b'\x7A', "PLY"),
            (b'\xAB', "PLB"), (b'\x2B', "PLD"),
        ]
        for data, expected in pulls:
            line = disasm.disassemble_instruction(data, 0x1000)
            assert line.mnemonic == expected


class TestIncrementDecrement:
    """Tests for INC/DEC instructions."""

    def test_inc_accumulator(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x1A', 0x1000)  # INC A
        assert line.mnemonic == "INC"
        assert line.operand == "A"

    def test_dec_accumulator(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x3A', 0x1000)  # DEC A
        assert line.mnemonic == "DEC"
        assert line.operand == "A"

    def test_inx_dex(self):
        disasm = Disassembler()
        assert disasm.disassemble_instruction(b'\xE8', 0x1000).mnemonic == "INX"
        assert disasm.disassemble_instruction(b'\xCA', 0x1000).mnemonic == "DEX"

    def test_iny_dey(self):
        disasm = Disassembler()
        assert disasm.disassemble_instruction(b'\xC8', 0x1000).mnemonic == "INY"
        assert disasm.disassemble_instruction(b'\x88', 0x1000).mnemonic == "DEY"


class TestAutoIOComments:
    """Tests for automatic I/O register comment generation."""

    def test_io_comment_enabled_by_default(self):
        disasm = Disassembler()
        assert disasm.auto_io_comments is True

    def test_io_comment_c000_keyboard(self):
        """Test keyboard register detection."""
        disasm = Disassembler()
        # LDA $C000
        line = disasm.disassemble_instruction(b'\xAD\x00\xC0', 0x1000)
        assert line.comment_source == "auto_io"
        assert "KEYBOARD" in line.comment or "KBD" in line.comment

    def test_io_comment_c030_speaker(self):
        """Test speaker register detection."""
        disasm = Disassembler()
        # LDA $C030
        line = disasm.disassemble_instruction(b'\xAD\x30\xC0', 0x1000)
        assert line.comment_source == "auto_io"
        assert "SPKR" in line.comment or "Speaker" in line.comment

    def test_io_comment_c034_bordercolor(self):
        """Test border color register detection."""
        disasm = Disassembler()
        # STA $C034
        line = disasm.disassemble_instruction(b'\x8D\x34\xC0', 0x1000)
        assert line.comment_source == "auto_io"
        assert "BORDER" in line.comment.upper()

    def test_io_comment_c036_cyareg(self):
        """Test CYAREG register detection (commonly confused with speaker)."""
        disasm = Disassembler()
        # LDA $C036
        line = disasm.disassemble_instruction(b'\xAD\x36\xC0', 0x1000)
        assert line.comment_source == "auto_io"
        assert "CYAREG" in line.comment or "Config" in line.comment
        # Must NOT mention speaker (common AI error)
        assert "speaker" not in line.comment.lower() or "enable" in line.comment.lower()

    def test_io_comment_disabled(self):
        """Test that I/O comments can be disabled."""
        disasm = Disassembler()
        disasm.auto_io_comments = False
        # LDA $C000
        line = disasm.disassemble_instruction(b'\xAD\x00\xC0', 0x1000)
        assert line.comment == ""
        assert line.comment_source == ""

    def test_io_comment_does_not_overwrite_user_comment(self):
        """Test that I/O auto-comments don't override existing comments."""
        disasm = Disassembler()
        disasm.set_comment(0x1000, "User's comment", source="user")
        # LDA $C000
        line = disasm.disassemble_instruction(b'\xAD\x00\xC0', 0x1000)
        assert line.comment == "User's comment"
        assert line.comment_source == "user"

    def test_io_comment_long_address(self):
        """Test I/O detection with 24-bit addressing."""
        disasm = Disassembler()
        # LDA $00C029 (long address format)
        line = disasm.disassemble_instruction(b'\xAF\x29\xC0\x00', 0x1000)
        assert line.comment_source == "auto_io"
        assert "NEWVIDEO" in line.comment or "video" in line.comment.lower()


class TestToolboxCallDetection:
    """Tests for toolbox call auto-comment generation."""

    def test_toolbox_call_with_ldx(self):
        """Test toolbox call detection with preceding LDX."""
        disasm = Disassembler()
        disasm.m_flag = False  # 16-bit mode for LDX
        disasm.x_flag = False

        # LDX #$0201 (Memory Manager StartUp)
        line1 = disasm.disassemble_instruction(b'\xA2\x01\x02', 0x1000)
        # JSL $E10000
        line2 = disasm.disassemble_instruction(b'\x22\x00\x00\xE1', 0x1003)

        assert line2.comment_source == "auto_toolbox"
        assert "Memory Manager" in line2.comment or "MMStartUp" in line2.comment

    def test_toolbox_call_tool_locator(self):
        """Test Tool Locator call detection."""
        disasm = Disassembler()
        disasm.m_flag = False
        disasm.x_flag = False

        # LDX #$0101 (Tool Locator BootInit)
        disasm.disassemble_instruction(b'\xA2\x01\x01', 0x1000)
        # JSL $E10000
        line = disasm.disassemble_instruction(b'\x22\x00\x00\xE1', 0x1003)

        assert "Tool Locator" in line.comment or "TLBootInit" in line.comment

    def test_toolbox_call_error_handling_bcs(self):
        """Test error handling pattern detection after toolbox call."""
        disasm = Disassembler()
        disasm.m_flag = False
        disasm.x_flag = False

        # LDX #$0901 (NewHandle)
        disasm.disassemble_instruction(b'\xA2\x01\x09', 0x1000)
        # JSL $E10000
        disasm.disassemble_instruction(b'\x22\x00\x00\xE1', 0x1003)
        # BCS error_handler (+8)
        line = disasm.disassemble_instruction(b'\xB0\x08', 0x1007)

        assert line.comment_source == "auto_pattern"
        assert "error" in line.comment.lower()

    def test_toolbox_call_with_params(self):
        """Test toolbox call with parameter count tracking."""
        disasm = Disassembler()
        disasm.m_flag = False
        disasm.x_flag = False

        # PEA $0000 - push result space
        disasm.disassemble_instruction(b'\xF4\x00\x00', 0x1000)
        # PEA $1234 - push param
        disasm.disassemble_instruction(b'\xF4\x34\x12', 0x1003)
        # LDX #$0901 (NewHandle)
        disasm.disassemble_instruction(b'\xA2\x01\x09', 0x1006)
        # JSL $E10000
        line = disasm.disassemble_instruction(b'\x22\x00\x00\xE1', 0x1009)

        assert line.comment_source == "auto_toolbox"
        # Should mention params pushed
        assert "param" in line.comment.lower() or "NewHandle" in line.comment


class TestGSOSCallDetection:
    """Tests for GS/OS and ProDOS 16 call detection."""

    def test_gsos_inline_call(self):
        """Test GS/OS inline call detection (JSL $E100B0)."""
        disasm = Disassembler()
        # JSL $E100B0
        line = disasm.disassemble_instruction(b'\x22\xB0\x00\xE1', 0x1000)

        assert line.comment_source == "auto_os"
        assert "GS/OS" in line.comment
        assert "inline" in line.comment.lower()

    def test_prodos16_call(self):
        """Test ProDOS 16 call detection (JSL $E100A8)."""
        disasm = Disassembler()
        # JSL $E100A8
        line = disasm.disassemble_instruction(b'\x22\xA8\x00\xE1', 0x1000)

        assert line.comment_source == "auto_os"
        assert "ProDOS 16" in line.comment

    def test_gsos_stack_call(self):
        """Test GS/OS stack call detection (JSL $E100A0)."""
        disasm = Disassembler()
        # JSL $E100A0
        line = disasm.disassemble_instruction(b'\x22\xA0\x00\xE1', 0x1000)

        assert line.comment_source == "auto_os"
        assert "GS/OS" in line.comment
        assert "stack" in line.comment.lower()


class TestProcessorModeComments:
    """Tests for REP/SEP processor mode comment generation."""

    def test_rep_30_full_16bit(self):
        """Test REP #$30 comment (full 16-bit mode)."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xC2\x30', 0x1000)

        assert line.comment_source == "auto_mode"
        assert "16-bit" in line.comment

    def test_sep_30_full_8bit(self):
        """Test SEP #$30 comment (full 8-bit mode)."""
        disasm = Disassembler()
        disasm.m_flag = False
        disasm.x_flag = False
        line = disasm.disassemble_instruction(b'\xE2\x30', 0x1000)

        assert line.comment_source == "auto_mode"
        assert "8-bit" in line.comment

    def test_rep_20_accumulator_only(self):
        """Test REP #$20 comment (16-bit accumulator only)."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xC2\x20', 0x1000)

        assert line.comment_source == "auto_mode"
        assert "16-bit" in line.comment and "accumulator" in line.comment.lower()

    def test_sep_10_index_only(self):
        """Test SEP #$10 comment (8-bit index only)."""
        disasm = Disassembler()
        disasm.x_flag = False
        line = disasm.disassemble_instruction(b'\xE2\x10', 0x1000)

        assert line.comment_source == "auto_mode"
        assert "8-bit" in line.comment and "index" in line.comment.lower()


class TestIdiomComments:
    """Tests for single-instruction idiom comment generation."""

    def test_rtl_comment(self):
        """Test RTL gets appropriate comment."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x6B', 0x1000)

        assert line.comment_source == "auto_idiom"
        assert "Return long" in line.comment or "24-bit" in line.comment

    def test_rti_comment(self):
        """Test RTI gets appropriate comment."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x40', 0x1000)

        assert line.comment_source == "auto_idiom"
        assert "interrupt" in line.comment.lower()

    def test_brk_with_signature(self):
        """Test BRK with signature byte."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x00\xA5', 0x1000)

        # BRK $A5 is GSBug signature
        assert "GSBug" in line.comment or "break" in line.comment.lower()

    def test_wdm_signature(self):
        """Test WDM gets debugger comment."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x42\x42', 0x1000)

        # WDM $42 is GSBug trace signature
        assert "GSBug" in line.comment or "debugger" in line.comment.lower()

    def test_cop_system_call(self):
        """Test COP gets system call comment."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x02\x00', 0x1000)

        # COP $00 is IIgs system call
        assert "system" in line.comment.lower() or "COP" in line.comment

    def test_cli_sei_comments(self):
        """Test interrupt enable/disable comments."""
        disasm = Disassembler()

        line_cli = disasm.disassemble_instruction(b'\x58', 0x1000)
        assert "interrupt" in line_cli.comment.lower()
        assert "enable" in line_cli.comment.lower()

        line_sei = disasm.disassemble_instruction(b'\x78', 0x1002)
        assert "interrupt" in line_sei.comment.lower()
        assert "disable" in line_sei.comment.lower()

    def test_stz_comment(self):
        """Test STZ gets clear memory comment."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\x9C\x00\x10', 0x1000)  # STZ $1000

        assert line.comment_source == "auto_idiom"
        assert "zero" in line.comment.lower() or "clear" in line.comment.lower()

    def test_stack_relative_load(self):
        """Test stack-relative addressing gets stack frame comment."""
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xA3\x03', 0x1000)  # LDA $03,S

        assert "stack" in line.comment.lower()


class TestPatternDetection:
    """Tests for multi-instruction pattern detection."""

    def test_phb_phk_plb_pattern(self):
        """Test PHB/PHK/PLB bank switch pattern."""
        disasm = Disassembler()

        # PHB
        disasm.disassemble_instruction(b'\x8B', 0x1000)
        # PHK
        disasm.disassemble_instruction(b'\x4B', 0x1001)
        # PLB
        line = disasm.disassemble_instruction(b'\xAB', 0x1002)

        # Pattern should be detected
        assert line.comment or 0x1000 in disasm._pattern_comments
        # Check for pattern in range
        lines = disasm.disassemble_range(b'\x8B\x4B\xAB', 0x2000)
        pattern_found = any("bank" in l.comment.lower() for l in lines if l.comment)
        assert pattern_found

    def test_clc_xce_pattern(self):
        """Test CLC/XCE native mode switch pattern.

        Note: CLC has an idiom comment which takes priority over pattern comment.
        The XCE instruction gets the mode switch comment via _IDIOM_COMMENTS.
        """
        disasm = Disassembler()
        lines = disasm.disassemble_range(b'\x18\xFB', 0x1000)

        # CLC gets idiom comment, XCE gets its own idiom comment
        assert lines[0].mnemonic == "CLC"
        assert lines[0].comment_source == "auto_idiom"
        assert lines[1].mnemonic == "XCE"
        # XCE has idiom comment about exchange carry/emulation
        assert lines[1].comment_source == "auto_idiom"
        assert "exchange" in lines[1].comment.lower() or "emulation" in lines[1].comment.lower()

    def test_sec_xce_pattern(self):
        """Test SEC/XCE emulation mode switch pattern."""
        disasm = Disassembler()
        lines = disasm.disassemble_range(b'\x38\xFB', 0x1000)

        pattern_found = any("emulation" in l.comment.lower() for l in lines if l.comment)
        assert pattern_found

    def test_tsc_tcd_pattern(self):
        """Test TSC/TCD direct page setup pattern."""
        disasm = Disassembler()
        lines = disasm.disassemble_range(b'\x3B\x5B', 0x1000)

        pattern_found = any("direct page" in l.comment.lower() for l in lines if l.comment)
        assert pattern_found


class TestBranchContextComments:
    """Tests for branch direction context (loop vs skip)."""

    def test_backward_bra_is_loop(self):
        """Test backward BRA gets loop comment."""
        disasm = Disassembler()
        # BRA -16 (backward)
        line = disasm.disassemble_instruction(b'\x80\xF0', 0x1000)

        assert line.comment_source == "auto_pattern"
        assert "loop" in line.comment.lower()

    def test_forward_beq_is_skip(self):
        """Test forward BEQ gets skip comment."""
        disasm = Disassembler()
        # BEQ +8 (forward)
        line = disasm.disassemble_instruction(b'\xF0\x08', 0x1000)

        assert line.comment_source == "auto_pattern"
        assert "skip" in line.comment.lower()

    def test_backward_bne_is_loop(self):
        """Test backward BNE gets loop while not equal comment."""
        disasm = Disassembler()
        # BNE -8 (backward)
        line = disasm.disassemble_instruction(b'\xD0\xF8', 0x1000)

        assert "loop" in line.comment.lower()
        assert "not" in line.comment.lower() or "!=" in line.comment

    def test_forward_bcs_is_skip(self):
        """Test forward BCS gets skip comment."""
        disasm = Disassembler()
        # BCS +8 (forward)
        line = disasm.disassemble_instruction(b'\xB0\x08', 0x1000)

        assert "skip" in line.comment.lower()


class TestRegisterTracking:
    """Tests for register value tracking and context."""

    def test_sta_zero_gets_clear_comment(self):
        """Test STA after LDA #$00 gets 'store zero' comment."""
        disasm = Disassembler()
        disasm.m_flag = True  # 8-bit

        # LDA #$00
        disasm.disassemble_instruction(b'\xA9\x00', 0x1000)
        # STA $80
        line = disasm.disassemble_instruction(b'\x85\x80', 0x1002)

        assert "zero" in line.comment.lower() or "clear" in line.comment.lower()

    def test_sta_ff_gets_all_bits_comment(self):
        """Test STA after LDA #$FF gets 'all bits' comment."""
        disasm = Disassembler()
        disasm.m_flag = True  # 8-bit

        # LDA #$FF
        disasm.disassemble_instruction(b'\xA9\xFF', 0x1000)
        # STA $80
        line = disasm.disassemble_instruction(b'\x85\x80', 0x1002)

        assert "-1" in line.comment or "all bits" in line.comment.lower()

    def test_stx_zero_gets_clear_comment(self):
        """Test STX after LDX #$00 gets 'store X=0' comment."""
        disasm = Disassembler()
        disasm.x_flag = True  # 8-bit

        # LDX #$00
        disasm.disassemble_instruction(b'\xA2\x00', 0x1000)
        # STX $80
        line = disasm.disassemble_instruction(b'\x86\x80', 0x1002)

        assert "zero" in line.comment.lower() or "clear" in line.comment.lower()

    def test_register_tracking_reset_on_pull(self):
        """Test register tracking resets after PLA/PLX/PLY."""
        disasm = Disassembler()
        disasm.m_flag = True

        # LDA #$00
        disasm.disassemble_instruction(b'\xA9\x00', 0x1000)
        assert disasm._reg_a == 0

        # PLA - pulls unknown value
        disasm.disassemble_instruction(b'\x68', 0x1002)
        assert disasm._reg_a is None

        # STA should not get "store zero" comment now
        line = disasm.disassemble_instruction(b'\x85\x80', 0x1003)
        assert "zero" not in line.comment.lower() or line.comment == ""


class TestAutoCommentIntegration:
    """Integration tests for auto-comment features working together."""

    def test_toolbox_call_sequence(self):
        """Test complete toolbox call sequence with all auto-comments."""
        disasm = Disassembler()
        disasm.m_flag = False
        disasm.x_flag = False

        # REP #$30 - should get mode comment
        lines = []
        lines.append(disasm.disassemble_instruction(b'\xC2\x30', 0x1000))

        # PEA $0000 - result space
        lines.append(disasm.disassemble_instruction(b'\xF4\x00\x00', 0x1002))

        # LDX #$0201 - Memory Manager StartUp
        lines.append(disasm.disassemble_instruction(b'\xA2\x01\x02', 0x1005))

        # JSL $E10000 - toolbox dispatch
        lines.append(disasm.disassemble_instruction(b'\x22\x00\x00\xE1', 0x1008))

        # BCS error (+8) - error handling
        lines.append(disasm.disassemble_instruction(b'\xB0\x08', 0x100C))

        # Verify auto-comments generated
        assert lines[0].comment_source == "auto_mode"  # REP #$30
        assert lines[3].comment_source == "auto_toolbox"  # JSL $E10000
        assert lines[4].comment_source == "auto_pattern"  # BCS error

    def test_io_takes_precedence_in_order(self):
        """Test that I/O comments are checked first."""
        disasm = Disassembler()
        # STA $C034 - border color
        line = disasm.disassemble_instruction(b'\x8D\x34\xC0', 0x1000)

        # Should have I/O comment, not idiom/pattern
        assert line.comment_source == "auto_io"

    def test_user_comment_never_overwritten(self):
        """Test user comments are preserved over all auto-comments."""
        disasm = Disassembler()
        disasm.set_comment(0x1000, "My important note", source="user")

        # Even with toolbox call setup, user comment preserved
        disasm.m_flag = False
        disasm.x_flag = False
        disasm.disassemble_instruction(b'\xA2\x01\x02', 0x0FFD)  # LDX #$0201

        # JSL $E10000 at address with user comment
        line = disasm.disassemble_instruction(b'\x22\x00\x00\xE1', 0x1000)

        assert line.comment == "My important note"
        assert line.comment_source == "user"


class TestDisassembleRangeStateReset:
    """disassemble_range must not leak processor mode across runs."""

    def test_range_resets_processor_flags(self):
        # REP #$30 switches to 16-bit A + index. A fresh range on the SAME
        # Disassembler must reset back to the 8-bit/emulation power-on default
        # rather than leaking the 16-bit mode from the prior run.
        disasm = Disassembler()
        # First range: contains REP #$30 to clear m/x flags.
        disasm.disassemble_range(b'\xC2\x30', 0x2000)
        assert disasm.m_flag is False
        assert disasm.x_flag is False

        # Second range starts clean: an LDA #imm must be sized as 8-bit (1 byte
        # operand) because the mode reset, not carried over as 16-bit.
        lines = disasm.disassemble_range(b'\xA9\x42', 0x3000)
        assert disasm.m_flag is True
        assert disasm.x_flag is True
        assert disasm.e_flag is True
        assert lines[0].mnemonic == "LDA"
        # 8-bit accumulator -> LDA #$xx consumes exactly opcode + 1 operand byte
        assert len(lines[0].bytes) == 2
        assert lines[0].operand == "#$42"


class TestKnownConstantsUniqueKeys:
    """The flat auto-comment table must not silently overwrite colliding keys."""

    def test_known_constants_zero_is_not_shadowed(self):
        # Regression: a duplicate 0x0000 ("modeCopy") used to shadow "Zero".
        assert "Zero" in Disassembler._KNOWN_CONSTANTS[0x0000]

    def test_known_constants_8000_is_mem_attr(self):
        # 0x8000 must resolve to the Memory-Manager attribute, not a later
        # colliding window-flag entry.
        assert "attrLocked" in Disassembler._KNOWN_CONSTANTS[0x8000]
