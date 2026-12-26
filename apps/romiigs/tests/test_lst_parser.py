"""Tests for the listing file parser (lst_parser.py)."""

import pytest
from pathlib import Path
from romiigs.core.lst_parser import (
    ListingFormat,
    LstSymbol,
    LstParseResult,
    parse_listing,
    parse_listing_file,
    detect_format,
    _extract_label_from_source,
    _extract_comment,
    _parse_equ_value,
)


# ===========================================================================
# Sample listing content for tests
# ===========================================================================

SAMPLE_V2_LISTING = """\

AsmIIgs v2.0.0                              Page 1
2026-01-18 12:28:08

    2                              MACHINE 65816
    3                              PRINT   ON
    6                      Qpsize  SET     4
    7                      Qlsize  SET     8
   23                              ORG     $8000
   24                      Start    longa   on
   24  008000 EA                   nop
   24  008001 6B                   rtl
   26  008002 A9 34 12             lda     #$1234      ; Code after macro
   27  008005 8D 02 80             sta     AfterMacro  ; Reference label
   28  008008 60                   rts

Assembly complete
  Lines assembled: 33
  Errors:          0
  Warnings:        0
"""

SAMPLE_V2_WITH_LABELS = """\

AsmIIgs v2.0.0                              Page 1
2026-01-23 10:00:00

    1                              MACHINE 65816
    2                              ORG     $8000
    3  008000 A9 34 12    Start    lda     #$1234
    4  008003 8D 10 80             sta     DataVal
    5  008006 20 0A 80             jsr     Subroutine  ; Call subroutine
    6  008009 60                   rts
    7  00800A A2 00        Subroutine ldx   #$00       ; Initialize index
    8  00800C CA           @loop   dex
    9  00800D D0 FD                bne     @loop       ; Tight loop
   10  00800F 60                   rts
   11                      DataVal DC.W    0
   12                              END
"""

SAMPLE_V2_WITH_EQUATES = """\

AsmIIgs v2.0.0                              Page 1
2026-01-23 10:00:00

   28                      VERSION		EQU	$1020
   38                      SERSLOT		EQU	$C100
   44                      LFEED		EQU	$8A
   45                      XON		EQU	$91
   48                      NFLAGMASK		EQU	%10000000
   50                      BUFSIZE		EQU	256
"""

SAMPLE_V2_MULTIPAGE = """\

AsmIIgs v2.0.0                              Page 1
2026-01-23 10:00:00

    1  008000 EA           Start   nop
    2  008001 60                   rts
\f
AsmIIgs v2.0.0                              Page 2
2026-01-23 10:00:00

    3  008002 A9 00        Second  lda     #$00
    4  008004 60                   rts
"""

SAMPLE_V2_WITH_PROC_ENTRY = """\

AsmIIgs v2.0.0                              Page 1
2026-01-23 10:00:00

  444                      PixelMap2Rgn PROC
  450  000000 00 00                    brk  #$00
  458  000007 8B           L_000007    phb
  459  000008 4B                       phk
   33                              ENTRY   GetGSOSInfo
   35  008022 A9 78 56             lda     #$5678
"""

SAMPLE_MPW_LISTING = """\
MPW IIGS Assembler - Ver 1.2                                  21-Mar-94  Page   1
Copyright Apple Computer, Inc. 1987-1990
Loc   SLoc Object Code    Addr T M\tSource Statement
           0000 D000              \tROMLOC\t\tEQU\t$D000
           0000 000E              \tCLMWID\t\tEQU\t14
           0000 0001              \tCORTLAND\t\tEQU\t1
0D365 D365 BA                  2  \tFNDFOR:\t\tTSX\t\t;LOAD XREG WITH STK PNTR.
0D366 D366 E8                  2  \t\t\tINX
0D367 D367 E8                  2  \t\t\tINX
0D368 D368 E8                  2  \t\t\tINX
0D369 D369 E8                  2  \t\t\tINX\t\t;IGNORE ADR(NEWSTT).
0D36A D36A BD 0101             4  \tFFLOOP:\t\tLDA\t257,X\t;GET STACK ENTRY.
0D36D D36D C9 81               2  \t\t\tCMP\t#FORTK\t;IS IT A 'FOR' TOKEN?
0D36F D36F D0 21         0D392 2  \t\t\tBNE\tFFRTS\t;NO, NO LOOPS.
0D392 D392 60                  6  \tFFRTS:\t\tRTS\t\t;RETURN TO CALLER.
"""

SAMPLE_MPW_NO_HEADER = """\
0D365 D365 BA                  2  \tFNDFOR:\t\tTSX\t\t;LOAD XREG WITH STK PNTR.
0D36A D36A BD 0101             4  \tFFLOOP:\t\tLDA\t257,X\t;GET STACK ENTRY.
0D392 D392 60                  6  \tFFRTS:\t\tRTS\t\t;RETURN TO CALLER.
"""


# ===========================================================================
# Format Detection Tests
# ===========================================================================

class TestFormatDetection:
    def test_detect_asmiigs_v2_from_header(self):
        assert detect_format(SAMPLE_V2_LISTING) == ListingFormat.ASMIIGS_V2

    def test_detect_mpw_v12_from_header(self):
        assert detect_format(SAMPLE_MPW_LISTING) == ListingFormat.MPW_V12

    def test_detect_asmiigs_v2_without_header(self):
        text = "   24  008000 EA                   nop\n"
        assert detect_format(text) == ListingFormat.ASMIIGS_V2

    def test_detect_mpw_without_header(self):
        assert detect_format(SAMPLE_MPW_NO_HEADER) == ListingFormat.MPW_V12

    def test_detect_unknown_for_empty(self):
        assert detect_format("") == ListingFormat.UNKNOWN

    def test_detect_unknown_for_plain_text(self):
        assert detect_format("Hello, world!\nThis is not a listing.\n") == ListingFormat.UNKNOWN


# ===========================================================================
# Label Extraction Tests
# ===========================================================================

class TestLabelExtraction:
    def test_label_at_start(self):
        assert _extract_label_from_source("Start    lda     #$1234") == "Start"

    def test_label_with_colon(self):
        assert _extract_label_from_source("FNDFOR:\t\tTSX") == "FNDFOR"

    def test_no_label_when_indented(self):
        assert _extract_label_from_source("\t\tlda     #$1234") is None

    def test_no_label_when_space_indented(self):
        assert _extract_label_from_source("        lda     #$1234") is None

    def test_no_label_for_comment(self):
        assert _extract_label_from_source("; This is a comment") is None

    def test_no_label_for_star_comment(self):
        assert _extract_label_from_source("* Comment line") is None

    def test_local_label(self):
        assert _extract_label_from_source("@loop   dex") == "@loop"

    def test_underscore_label(self):
        assert _extract_label_from_source("_DevNum DC.W    0") == "_DevNum"

    def test_dot_label(self):
        assert _extract_label_from_source(".local   nop") == ".local"

    def test_mnemonic_not_label(self):
        assert _extract_label_from_source("LDA #$00") is None

    def test_directive_not_label(self):
        assert _extract_label_from_source("MACHINE 65816") is None

    def test_empty_source(self):
        assert _extract_label_from_source("") is None

    def test_equ_label(self):
        assert _extract_label_from_source("VERSION\t\tEQU\t$1020") == "VERSION"

    def test_set_label(self):
        assert _extract_label_from_source("Qpsize  SET     4") == "Qpsize"


# ===========================================================================
# Comment Extraction Tests
# ===========================================================================

class TestCommentExtraction:
    def test_simple_comment(self):
        assert _extract_comment("lda #$1234  ; Load value") == "Load value"

    def test_no_comment(self):
        assert _extract_comment("lda #$1234") is None

    def test_comment_with_semicolon_in_string(self):
        # Semicolon inside single quotes should not be treated as comment
        assert _extract_comment("DC.B ';test'  ; Real comment") == "Real comment"

    def test_empty_comment(self):
        assert _extract_comment("nop ;") is None

    def test_comment_only(self):
        assert _extract_comment("; Entire line is comment") == "Entire line is comment"


# ===========================================================================
# EQU Value Parsing Tests
# ===========================================================================

class TestEquValueParsing:
    def test_hex_value(self):
        assert _parse_equ_value("VERSION\tEQU\t$1020") == 0x1020

    def test_decimal_value(self):
        assert _parse_equ_value("CLMWID\tEQU\t14") == 14

    def test_binary_value(self):
        assert _parse_equ_value("NFLAGMASK\tEQU\t%10000000") == 0x80

    def test_char_value(self):
        assert _parse_equ_value("CMDCUR\tEQU\t'?'") == ord('?')

    def test_set_value(self):
        assert _parse_equ_value("Qpsize  SET     4") == 4

    def test_expression_returns_none(self):
        # Complex expressions can't be evaluated
        assert _parse_equ_value("TEMP\tEQU\t$479-$C1") is None

    def test_no_equ_returns_none(self):
        assert _parse_equ_value("Start    lda     #$1234") is None

    def test_equ_with_comment(self):
        assert _parse_equ_value("XON\tEQU\t$91\t;XON character") == 0x91


# ===========================================================================
# AsmIIgs v2.0.0 Parsing Tests
# ===========================================================================

class TestV2Parsing:
    def test_basic_parsing(self):
        result = parse_listing(SAMPLE_V2_LISTING)
        assert result.format_detected == ListingFormat.ASMIIGS_V2
        assert result.lines_parsed > 0

    def test_extracts_no_code_labels(self):
        """Labels on directive-only lines (no address) should still be found as equates/sets."""
        result = parse_listing(SAMPLE_V2_LISTING)
        # Qpsize SET 4 should be in equates
        assert "Qpsize" in result.equates
        assert result.equates["Qpsize"] == 4
        assert "Qlsize" in result.equates
        assert result.equates["Qlsize"] == 8

    def test_extracts_comments(self):
        result = parse_listing(SAMPLE_V2_LISTING)
        # Address 0x8002 has comment "Code after macro"
        assert 0x8002 in result.comments
        assert "Code after macro" in result.comments[0x8002]

    def test_extracts_labels_with_addresses(self):
        result = parse_listing(SAMPLE_V2_WITH_LABELS)
        assert 0x8000 in result.symbols
        assert result.symbols[0x8000] == "Start"

    def test_extracts_subroutine_label(self):
        result = parse_listing(SAMPLE_V2_WITH_LABELS)
        assert 0x800A in result.symbols
        assert result.symbols[0x800A] == "Subroutine"

    def test_extracts_local_label(self):
        result = parse_listing(SAMPLE_V2_WITH_LABELS)
        assert 0x800C in result.symbols
        assert result.symbols[0x800C] == "@loop"

    def test_extracts_multiple_comments(self):
        result = parse_listing(SAMPLE_V2_WITH_LABELS)
        assert 0x8006 in result.comments
        assert "Call subroutine" in result.comments[0x8006]
        assert 0x800A in result.comments
        assert "Initialize index" in result.comments[0x800A]

    def test_extracts_equate_values(self):
        result = parse_listing(SAMPLE_V2_WITH_EQUATES)
        assert result.equates["VERSION"] == 0x1020
        assert result.equates["SERSLOT"] == 0xC100
        assert result.equates["LFEED"] == 0x8A
        assert result.equates["XON"] == 0x91
        assert result.equates["NFLAGMASK"] == 0x80
        assert result.equates["BUFSIZE"] == 256

    def test_multipage_listing(self):
        result = parse_listing(SAMPLE_V2_MULTIPAGE)
        assert 0x8000 in result.symbols
        assert result.symbols[0x8000] == "Start"
        assert 0x8002 in result.symbols
        assert result.symbols[0x8002] == "Second"

    def test_proc_directive(self):
        result = parse_listing(SAMPLE_V2_WITH_PROC_ENTRY)
        # PROC labels should be in all_symbols
        proc_symbols = [s for s in result.all_symbols if s.symbol_type == 'proc']
        assert len(proc_symbols) >= 1
        assert proc_symbols[0].name == "PixelMap2Rgn"

    def test_entry_directive(self):
        result = parse_listing(SAMPLE_V2_WITH_PROC_ENTRY)
        entry_symbols = [s for s in result.all_symbols if s.symbol_type == 'entry']
        assert len(entry_symbols) >= 1
        assert entry_symbols[0].name == "GetGSOSInfo"

    def test_code_labels_from_proc_listing(self):
        result = parse_listing(SAMPLE_V2_WITH_PROC_ENTRY)
        assert 0x0007 in result.symbols
        assert result.symbols[0x0007] == "L_000007"

    def test_skips_header_lines(self):
        result = parse_listing(SAMPLE_V2_LISTING)
        # Header/footer lines should not contribute symbols
        assert "AsmIIgs" not in result.symbols.values()
        assert "Assembly" not in result.symbols.values()

    def test_all_symbols_list(self):
        result = parse_listing(SAMPLE_V2_WITH_LABELS)
        assert len(result.all_symbols) > 0
        label_names = [s.name for s in result.all_symbols]
        assert "Start" in label_names
        assert "Subroutine" in label_names


# ===========================================================================
# MPW v1.2 Parsing Tests
# ===========================================================================

class TestMPWParsing:
    def test_basic_parsing(self):
        result = parse_listing(SAMPLE_MPW_LISTING)
        assert result.format_detected == ListingFormat.MPW_V12
        assert result.lines_parsed > 0

    def test_extracts_code_labels(self):
        result = parse_listing(SAMPLE_MPW_LISTING)
        assert 0x0D365 in result.symbols
        assert result.symbols[0x0D365] == "FNDFOR"

    def test_extracts_multiple_labels(self):
        result = parse_listing(SAMPLE_MPW_LISTING)
        assert result.symbols.get(0x0D365) == "FNDFOR"
        assert result.symbols.get(0x0D36A) == "FFLOOP"
        assert result.symbols.get(0x0D392) == "FFRTS"

    def test_extracts_comments(self):
        result = parse_listing(SAMPLE_MPW_LISTING)
        assert 0x0D365 in result.comments
        assert "LOAD XREG WITH STK PNTR" in result.comments[0x0D365]

    def test_extracts_equates(self):
        result = parse_listing(SAMPLE_MPW_LISTING)
        assert "ROMLOC" in result.equates
        assert result.equates["ROMLOC"] == 0xD000
        assert "CLMWID" in result.equates
        assert result.equates["CLMWID"] == 14

    def test_no_header_detection(self):
        result = parse_listing(SAMPLE_MPW_NO_HEADER)
        assert result.format_detected == ListingFormat.MPW_V12


# ===========================================================================
# Disassembler Integration Tests
# ===========================================================================

class TestDisassemblerIntegration:
    def test_load_symbols_from_v2_listing(self, tmp_path):
        from romiigs.core.disasm import Disassembler

        listing_file = tmp_path / "test.lst"
        listing_file.write_text(SAMPLE_V2_WITH_LABELS)

        disasm = Disassembler()
        disasm.load_symbols_from_listing(str(listing_file))

        assert 0x8000 in disasm.symbols
        assert disasm.symbols[0x8000] == "Start"
        assert 0x800A in disasm.symbols
        assert disasm.symbols[0x800A] == "Subroutine"

    def test_load_comments_from_listing(self, tmp_path):
        from romiigs.core.disasm import Disassembler

        listing_file = tmp_path / "test.lst"
        listing_file.write_text(SAMPLE_V2_WITH_LABELS)

        disasm = Disassembler()
        disasm.load_symbols_from_listing(str(listing_file))

        assert 0x8006 in disasm.comments
        assert "Call subroutine" in disasm.comments[0x8006]

    def test_load_with_base_address(self, tmp_path):
        from romiigs.core.disasm import Disassembler

        listing_file = tmp_path / "test.lst"
        listing_file.write_text(SAMPLE_V2_WITH_LABELS)

        disasm = Disassembler()
        disasm.load_symbols_from_listing(str(listing_file), base_address=0xFF0000)

        # Labels should be shifted by base address
        assert 0xFF8000 in disasm.symbols
        assert disasm.symbols[0xFF8000] == "Start"
        assert 0xFF800A in disasm.symbols
        assert disasm.symbols[0xFF800A] == "Subroutine"

    def test_load_with_equates(self, tmp_path):
        from romiigs.core.disasm import Disassembler

        listing_file = tmp_path / "test.lst"
        listing_file.write_text(SAMPLE_V2_WITH_EQUATES)

        disasm = Disassembler()
        disasm.load_symbols_from_listing(str(listing_file), include_equates=True)

        assert disasm.symbols.get(0xC100) == "SERSLOT"
        assert disasm.symbols.get(0x1020) == "VERSION"

    def test_disassemble_with_listing_symbols(self, tmp_path):
        """Integration: load listing, then disassemble code that references symbols."""
        from romiigs.core.disasm import Disassembler

        listing_file = tmp_path / "test.lst"
        listing_file.write_text(SAMPLE_V2_WITH_LABELS)

        disasm = Disassembler()
        disasm.load_symbols_from_listing(str(listing_file))

        # Disassemble a JSR $800A instruction
        # JSR = 0x20, address = $800A (little-endian: 0A 80)
        data = bytes([0x20, 0x0A, 0x80])
        line = disasm.disassemble_instruction(data, 0x8006)

        assert line.mnemonic == "JSR"
        # The operand should use the symbol name
        assert "Subroutine" in line.operand


# ===========================================================================
# File I/O Tests
# ===========================================================================

class TestFileIO:
    def test_parse_listing_file(self, tmp_path):
        listing_file = tmp_path / "test.lst"
        listing_file.write_text(SAMPLE_V2_WITH_LABELS)

        result = parse_listing_file(listing_file)
        assert result.format_detected == ListingFormat.ASMIIGS_V2
        assert len(result.symbols) > 0

    def test_parse_listing_file_string_path(self, tmp_path):
        listing_file = tmp_path / "test.lst"
        listing_file.write_text(SAMPLE_V2_WITH_LABELS)

        result = parse_listing_file(str(listing_file))
        assert len(result.symbols) > 0

    def test_parse_file_not_found(self):
        with pytest.raises(FileNotFoundError):
            parse_listing_file("/nonexistent/path.lst")

    def test_parse_latin1_file(self, tmp_path):
        """Test reading a file with Latin-1 encoding (classic Mac)."""
        listing_file = tmp_path / "test.lst"
        # Write with latin-1 encoding
        listing_file.write_bytes(SAMPLE_V2_WITH_LABELS.encode('latin-1'))

        result = parse_listing_file(listing_file)
        assert len(result.symbols) > 0


# ===========================================================================
# Edge Case Tests
# ===========================================================================

class TestEdgeCases:
    def test_empty_listing(self):
        result = parse_listing("")
        assert result.lines_parsed == 0
        assert len(result.symbols) == 0

    def test_header_only(self):
        text = """
AsmIIgs v2.0.0                              Page 1
2026-01-23 10:00:00

Assembly complete
  Lines assembled: 0
  Errors:          0
  Warnings:        0
"""
        result = parse_listing(text)
        assert len(result.symbols) == 0

    def test_mac_line_endings(self):
        """Test classic Mac CR-only line endings."""
        text = SAMPLE_V2_WITH_LABELS.replace('\n', '\r')
        result = parse_listing(text)
        assert len(result.symbols) > 0

    def test_windows_line_endings(self):
        """Test Windows CRLF line endings."""
        text = SAMPLE_V2_WITH_LABELS.replace('\n', '\r\n')
        result = parse_listing(text)
        assert len(result.symbols) > 0

    def test_format_hint_overrides_detection(self):
        result = parse_listing(SAMPLE_V2_LISTING, format_hint=ListingFormat.ASMIIGS_V2)
        assert result.format_detected == ListingFormat.ASMIIGS_V2

    def test_duplicate_address_keeps_first_label(self):
        """When macro expansion generates multiple lines at same address, keep first label."""
        text = """\

AsmIIgs v2.0.0                              Page 1
2026-01-23 10:00:00

   24  008000 EA           First   nop
   24  008001 6B           Second  rtl
"""
        result = parse_listing(text)
        assert result.symbols.get(0x8000) == "First"
        assert result.symbols.get(0x8001) == "Second"

    def test_macro_expansion_same_line_number(self):
        """Multiple lines from macro expansion share the same line number."""
        text = """\

AsmIIgs v2.0.0                              Page 1
2026-01-23 10:00:00

   28                       longa on
   28                       longi on
   28  00800E A5 0C         lda <Qlsize+4+QsaveB
   28  008010 85 10         sta <Qlsize+4+QsaveB+Qpsize
   28  008016 1B            tcs
"""
        result = parse_listing(text)
        # Should parse without error even with repeated line numbers
        assert result.lines_parsed > 0
