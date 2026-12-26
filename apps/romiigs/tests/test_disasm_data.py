"""Tests for region-aware disassembly with data directives."""

import pytest
from romiigs.core.disasm import Disassembler, DisasmLine
from romiigs.core.region_map import RegionType, RegionSource, Region, RegionMap


class TestDataDirectiveFields:
    """Tests for the new is_data and data_directive fields on DisasmLine."""

    def test_code_line_defaults(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xEA', 0)  # NOP
        assert line.is_data is False
        assert line.data_directive == ""

    def test_data_line_has_is_data(self):
        disasm = Disassembler()
        rm = RegionMap(16)
        rm.add_region(Region(start=0, end=16, region_type=RegionType.FILL,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"fill_byte": 0x00}))
        disasm.set_region_map(rm)
        lines = disasm.disassemble_range(bytes(16), 0)
        assert len(lines) >= 1
        assert lines[0].is_data is True
        assert lines[0].data_directive == "DS.B"


class TestFillDirective:
    """Tests for DS.B fill directives."""

    def test_fill_emits_ds_b(self):
        disasm = Disassembler()
        rm = RegionMap(8)
        rm.add_region(Region(start=0, end=8, region_type=RegionType.FILL,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"fill_byte": 0xFF}))
        disasm.set_region_map(rm)
        lines = disasm.disassemble_range(b'\xFF' * 8, 0)
        assert len(lines) == 1
        assert lines[0].mnemonic == "DS.B"
        assert "8" in lines[0].operand
        assert "$FF" in lines[0].operand

    def test_fill_with_label(self):
        disasm = Disassembler()
        rm = RegionMap(4)
        rm.add_region(Region(start=0, end=4, region_type=RegionType.FILL,
                             source=RegionSource.AUTO_DETECTED,
                             label="padding",
                             metadata={"fill_byte": 0x00}))
        disasm.set_region_map(rm)
        lines = disasm.disassemble_range(bytes(4), 0)
        assert lines[0].label == "padding"


class TestStringDirective:
    """Tests for DC.S string directives."""

    def test_ascii_string_emits_dc_s(self):
        disasm = Disassembler()
        text = "Hello"
        data = text.encode("ascii") + b'\x00'
        rm = RegionMap(len(data))
        rm.add_region(Region(start=0, end=len(data),
                             region_type=RegionType.STRING_C,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"text": text}))
        disasm.set_region_map(rm)
        lines = disasm.disassemble_range(data, 0)
        assert len(lines) == 1
        assert lines[0].mnemonic == "DC.S"
        assert "Hello" in lines[0].operand
        assert lines[0].is_data is True

    def test_high_ascii_string(self):
        disasm = Disassembler()
        rm = RegionMap(5)
        rm.add_region(Region(start=0, end=5,
                             region_type=RegionType.STRING_HIGH,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"text": "HELLO"}))
        disasm.set_region_map(rm)
        data = bytes([0xC8, 0xC5, 0xCC, 0xCC, 0xCF])
        lines = disasm.disassemble_range(data, 0)
        assert lines[0].data_directive == "DC.S"


class TestByteDirective:
    """Tests for DC.B byte data directives."""

    def test_data_byte_emits_dc_b(self):
        disasm = Disassembler()
        rm = RegionMap(4)
        rm.add_region(Region(start=0, end=4,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.AUTO_DETECTED))
        disasm.set_region_map(rm)
        data = b'\x12\x34\x56\x78'
        lines = disasm.disassemble_range(data, 0)
        assert len(lines) >= 1
        assert lines[0].mnemonic == "DC.B"
        assert lines[0].is_data is True

    def test_byte_data_max_per_line(self):
        disasm = Disassembler()
        rm = RegionMap(16)
        rm.add_region(Region(start=0, end=16,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.AUTO_DETECTED))
        disasm.set_region_map(rm)
        data = bytes(range(16))
        lines = disasm.disassemble_range(data, 0)
        # Should split into 8-byte lines
        assert len(lines) == 2
        assert len(lines[0].bytes) == 8
        assert len(lines[1].bytes) == 8


class TestWordDirective:
    """Tests for DC.W word data directives."""

    def test_data_word_emits_dc_w(self):
        disasm = Disassembler()
        rm = RegionMap(4)
        rm.add_region(Region(start=0, end=4,
                             region_type=RegionType.DATA_WORD,
                             source=RegionSource.AUTO_DETECTED))
        disasm.set_region_map(rm)
        data = b'\x34\x12\x78\x56'  # $1234, $5678
        lines = disasm.disassemble_range(data, 0)
        assert len(lines) == 2
        assert lines[0].mnemonic == "DC.W"
        assert "$1234" in lines[0].operand
        assert "$5678" in lines[1].operand

    def test_word_with_symbol(self):
        disasm = Disassembler()
        disasm.set_symbol(0x1234, "ENTRY")
        rm = RegionMap(2)
        rm.add_region(Region(start=0, end=2,
                             region_type=RegionType.DATA_WORD,
                             source=RegionSource.AUTO_DETECTED))
        disasm.set_region_map(rm)
        data = b'\x34\x12'
        lines = disasm.disassemble_range(data, 0)
        assert lines[0].operand == "ENTRY"


class TestTableDirective:
    """Tests for table directives."""

    def test_jump_table_word(self):
        disasm = Disassembler()
        rm = RegionMap(6)
        rm.add_region(Region(start=0, end=6,
                             region_type=RegionType.TABLE_JUMP,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"entry_size": 2, "entry_count": 3}))
        disasm.set_region_map(rm)
        data = b'\x00\x10\x00\x20\x00\x30'
        lines = disasm.disassemble_range(data, 0)
        assert len(lines) == 3
        assert all(l.mnemonic == "DC.W" for l in lines)

    def test_jump_table_long(self):
        disasm = Disassembler()
        rm = RegionMap(6)
        rm.add_region(Region(start=0, end=6,
                             region_type=RegionType.TABLE_JUMP,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"entry_size": 3, "entry_count": 2}))
        disasm.set_region_map(rm)
        data = b'\x00\x00\xFC\x00\x10\xFC'
        lines = disasm.disassemble_range(data, 0)
        assert len(lines) == 2
        assert all(l.mnemonic == "DC.L" for l in lines)


class TestMixedCodeData:
    """Tests for mixed code and data regions."""

    def test_code_then_data(self):
        disasm = Disassembler()
        rm = RegionMap(6)
        # First 3 bytes: code (NOP NOP RTS)
        # Next 3 bytes: data
        rm.add_region(Region(start=3, end=6,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.AUTO_DETECTED))
        disasm.set_region_map(rm)
        data = b'\xEA\xEA\x60\x12\x34\x56'
        lines = disasm.disassemble_range(data, 0)
        # Code lines: NOP, NOP, RTS
        code_lines = [l for l in lines if not l.is_data]
        data_lines = [l for l in lines if l.is_data]
        assert len(code_lines) == 3
        assert len(data_lines) >= 1

    def test_no_region_map_disassembles_normally(self):
        disasm = Disassembler()
        # No region map set — everything is disassembled as code
        data = b'\xEA\x60'
        lines = disasm.disassemble_range(data, 0)
        assert len(lines) == 2
        assert all(not l.is_data for l in lines)

    def test_unknown_region_disassembles_as_code(self):
        disasm = Disassembler()
        rm = RegionMap(2)
        # No region at these addresses — treated as UNKNOWN → code
        disasm.set_region_map(rm)
        data = b'\xEA\x60'
        lines = disasm.disassemble_range(data, 0)
        assert len(lines) == 2
        assert all(not l.is_data for l in lines)

    def test_code_region_disassembles_as_code(self):
        disasm = Disassembler()
        rm = RegionMap(3)
        rm.add_region(Region(start=0, end=3,
                             region_type=RegionType.CODE,
                             source=RegionSource.AUTO_DETECTED))
        disasm.set_region_map(rm)
        data = b'\xEA\xEA\x60'
        lines = disasm.disassemble_range(data, 0)
        assert all(not l.is_data for l in lines)


class TestFormatLine:
    """Tests for Disassembler.format_line()."""

    def test_format_code_line_with_bytes(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xEA', 0xFF0000)
        text = disasm.format_line(line, show_bytes=True)
        assert "$FF0000" in text
        assert "NOP" in text
        assert "EA" in text

    def test_format_code_line_without_bytes(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xEA', 0xFF0000)
        text = disasm.format_line(line, show_bytes=False)
        assert "$FF0000" in text
        assert "NOP" in text

    def test_format_line_with_label(self):
        disasm = Disassembler()
        disasm.set_symbol(0xFF0000, "Entry")
        line = disasm.disassemble_instruction(b'\xEA', 0xFF0000)
        text = disasm.format_line(line)
        assert "Entry:" in text
        assert "NOP" in text

    def test_format_line_with_comment(self):
        disasm = Disassembler()
        disasm.set_comment(0xFF0000, "Start here")
        line = disasm.disassemble_instruction(b'\xEA', 0xFF0000)
        text = disasm.format_line(line)
        assert "; Start here" in text

    def test_format_data_directive(self):
        disasm = Disassembler()
        rm = RegionMap(8)
        rm.add_region(Region(start=0, end=8, region_type=RegionType.FILL,
                             source=RegionSource.AUTO_DETECTED,
                             metadata={"fill_byte": 0xFF}))
        disasm.set_region_map(rm)
        lines = disasm.disassemble_range(b'\xFF' * 8, 0)
        text = disasm.format_line(lines[0])
        assert "DS.B" in text

    def test_format_line_with_operand(self):
        disasm = Disassembler()
        line = disasm.disassemble_instruction(b'\xA9\x42', 0xFF0000)  # LDA #$42
        text = disasm.format_line(line)
        assert "LDA" in text
        assert "#$42" in text


class TestExportDisassembly:
    """Tests for exporting disassembly to file format."""

    def test_export_full_range(self):
        """Verify disassemble_range + format_line produces valid output."""
        disasm = Disassembler()
        data = b'\xEA\xEA\x60'  # NOP NOP RTS
        lines = disasm.disassemble_range(data, 0xFF0000)
        assert len(lines) == 3
        output = []
        for line in lines:
            output.append(disasm.format_line(line))
        text = "\n".join(output)
        assert "NOP" in text
        assert "RTS" in text
        assert "$FF0000" in text

    def test_export_mixed_code_data(self):
        """Verify export with both code and data regions."""
        disasm = Disassembler()
        rm = RegionMap(6)
        rm.add_region(Region(start=3, end=6,
                             region_type=RegionType.DATA_BYTE,
                             source=RegionSource.AUTO_DETECTED))
        disasm.set_region_map(rm)
        data = b'\xEA\xEA\x60\x12\x34\x56'
        lines = disasm.disassemble_range(data, 0)
        output = []
        for line in lines:
            output.append(disasm.format_line(line))
        text = "\n".join(output)
        assert "NOP" in text
        assert "DC.B" in text

    def test_export_with_symbols(self):
        """Verify symbols appear in exported text."""
        disasm = Disassembler()
        disasm.set_symbol(0xFF0000, "RESET")
        disasm.set_comment(0xFF0000, "Reset vector handler")
        data = b'\xEA\x60'
        lines = disasm.disassemble_range(data, 0xFF0000)
        output = []
        for line in lines:
            output.append(disasm.format_line(line))
        text = "\n".join(output)
        assert "RESET:" in text
        assert "Reset vector handler" in text
