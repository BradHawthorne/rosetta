"""Assembly listing file parser for symbol resolution.

Parses .lst files produced by AsmIIgs v2.0.0 (Rosetta toolchain) and
MPW IIGS Assembler v1.2 (original Apple) to extract address-to-symbol
mappings, comments, and equate definitions for disassembly annotation.

Listing Format Summary
======================

AsmIIgs v2.0.0 (fixed-column):
    Col 0-4:  Line number (decimal, right-justified)
    Col 5-6:  Two spaces
    Col 7-12: 6-digit hex address (or spaces if no code)
    Col 13:   Space
    Col 14-25: Object bytes (up to 4, each "XX ", or spaces)
    Col 26:   Space
    Col 27+:  Source statement

MPW v1.2 (variable-column, tab-delimited source):
    Col 0-4:  Loc (5 hex digits, or spaces for EQU)
    Col 6-9:  SLoc (4 hex digits)
    Object code, optional branch target, T/M flags
    Tab-delimited source statement
"""

import re
from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Optional


class ListingFormat(Enum):
    """Detected listing file format."""
    ASMIIGS_V2 = auto()   # Rosetta AsmIIgs v2.0.0
    MPW_V12 = auto()      # Apple MPW IIGS Assembler v1.2
    UNKNOWN = auto()


@dataclass
class LstSymbol:
    """A symbol extracted from a listing file."""
    name: str
    address: int
    symbol_type: str   # 'label', 'equ', 'set', 'entry', 'proc'
    source_line: int = 0


@dataclass
class LstParseResult:
    """Results from parsing a listing file."""
    symbols: dict[int, str] = field(default_factory=dict)
    comments: dict[int, str] = field(default_factory=dict)
    equates: dict[str, int] = field(default_factory=dict)
    all_symbols: list[LstSymbol] = field(default_factory=list)
    format_detected: ListingFormat = ListingFormat.UNKNOWN
    lines_parsed: int = 0
    errors: list[str] = field(default_factory=list)


# 65816 instruction mnemonics for distinguishing labels from instructions
_MNEMONICS = frozenset({
    'ADC', 'AND', 'ASL', 'BCC', 'BCS', 'BEQ', 'BIT', 'BMI', 'BNE', 'BPL',
    'BRA', 'BRK', 'BRL', 'BVC', 'BVS', 'CLC', 'CLD', 'CLI', 'CLV', 'CMP',
    'COP', 'CPX', 'CPY', 'DEC', 'DEX', 'DEY', 'EOR', 'INC', 'INX', 'INY',
    'JML', 'JMP', 'JSL', 'JSR', 'LDA', 'LDX', 'LDY', 'LSR', 'MVN', 'MVP',
    'NOP', 'ORA', 'PEA', 'PEI', 'PER', 'PHA', 'PHB', 'PHD', 'PHK', 'PHP',
    'PHX', 'PHY', 'PLA', 'PLB', 'PLD', 'PLP', 'PLX', 'PLY', 'REP', 'ROL',
    'ROR', 'RTI', 'RTL', 'RTS', 'SBC', 'SEC', 'SED', 'SEI', 'SEP', 'STA',
    'STP', 'STX', 'STY', 'STZ', 'TAX', 'TAY', 'TCD', 'TCS', 'TDC', 'TRB',
    'TSB', 'TSC', 'TSX', 'TXA', 'TXS', 'TXY', 'TYA', 'TYX', 'WAI', 'WDM',
    'XBA', 'XCE',
})

# Assembler directives that are NOT labels
_DIRECTIVES = frozenset({
    'MACHINE', 'PRINT', 'ORG', 'END', 'INCLUDE', 'MACRO', 'ENDM', 'MEND',
    'IF', 'ELSE', 'ENDIF', 'THEN', 'DO', 'FIN', 'LONGA', 'LONGI', 'MSB',
    'TITLE', 'EJECT', 'PAGE', 'LIST', 'NOLIST', 'EXPORT', 'IMPORT',
    'DS', 'DS.B', 'DS.W', 'DS.L', 'DC', 'DC.B', 'DC.W', 'DC.L',
    'HEX', 'STRING', 'DCI', 'DA', 'DW', 'DB', 'DDB', 'DFB', 'ADR', 'ADRL',
    'USING', 'RECORD', 'ENDR', 'ALIGN', 'CODECHK', 'DATACHK',
    'REL', 'GEQU', 'OBJEND', 'ANOP',
})


def _extract_comment(source: str) -> Optional[str]:
    """Extract the comment from a source line, ignoring ';' inside quotes."""
    in_single = False
    in_double = False
    for i, ch in enumerate(source):
        if ch == "'" and not in_double:
            in_single = not in_single
        elif ch == '"' and not in_single:
            in_double = not in_double
        elif ch == ';' and not in_single and not in_double:
            comment = source[i + 1:].strip()
            return comment if comment else None
    return None


def _extract_label_from_source(source: str) -> Optional[str]:
    """Extract a label from the source field of a listing line.

    Labels start at the beginning of the source field (no leading whitespace).
    They may optionally end with ':'.
    """
    if not source:
        return None
    # If line starts with whitespace, it's an instruction/directive, no label
    if source[0] in (' ', '\t'):
        return None
    # Comment-only lines
    if source[0] in (';', '*'):
        return None

    # First token is the label candidate
    parts = re.split(r'[\s:]+', source, maxsplit=1)
    if not parts:
        return None

    label = parts[0].rstrip(':')
    if not label:
        return None

    # Filter out things that aren't labels
    upper = label.upper()
    if upper in _MNEMONICS or upper in _DIRECTIVES:
        return None

    # Labels must start with a letter, underscore, or '@' (local label)
    if not (label[0].isalpha() or label[0] in ('_', '@', '.')):
        return None

    return label


def _parse_equ_value(source: str) -> Optional[int]:
    """Parse the value from an EQU or SET directive in source text.

    Handles: EQU $1234, EQU 1234, EQU %10101010, EQU 'A'
    Does not handle complex expressions (returns None for those).
    """
    # Find EQU or SET or GEQU
    match = re.search(r'\b(?:EQU|SET|GEQU)\s+(.+?)(?:\s*;.*)?$', source, re.IGNORECASE)
    if not match:
        return None

    value_str = match.group(1).strip()

    # Hex: $XXXX
    hex_match = re.match(r'^\$([0-9A-Fa-f]+)$', value_str)
    if hex_match:
        return int(hex_match.group(1), 16)

    # Binary: %BBBB
    bin_match = re.match(r'^%([01]+)$', value_str)
    if bin_match:
        return int(bin_match.group(1), 2)

    # Character: 'X'
    char_match = re.match(r"^'(.)'$", value_str)
    if char_match:
        return ord(char_match.group(1))

    # Decimal
    dec_match = re.match(r'^(\d+)$', value_str)
    if dec_match:
        return int(dec_match.group(1))

    # Expression - can't parse, return None
    return None


def detect_format(text: str) -> ListingFormat:
    """Detect the listing file format from its content.

    Args:
        text: The full text content of the listing file.

    Returns:
        The detected ListingFormat.
    """
    # Normalize line endings for consistent scanning
    normalized = text.replace('\r\n', '\n').replace('\r', '\n')

    # Check for AsmIIgs v2.0.0 header
    if 'AsmIIgs v2' in normalized or 'AsmIIgs v1' in normalized:
        return ListingFormat.ASMIIGS_V2

    # Check for MPW header
    if 'MPW IIGS Assembler' in normalized or 'MPW IIgs Assembler' in normalized:
        return ListingFormat.MPW_V12

    # Heuristic: scan lines for format-specific patterns.
    # MPW files without headers may have hundreds of EQU/comment lines
    # before the first code line, so we check up to 500 lines.
    v2_score = 0
    mpw_score = 0
    lines_checked = 0

    for line in normalized.split('\n')[:500]:
        stripped = line.strip()
        if not stripped:
            continue
        lines_checked += 1

        # AsmIIgs v2 code lines: decimal line number + 6-digit hex address
        if re.match(r'^\d{1,5}\s{2}[0-9A-Fa-f]{6}\s', stripped):
            v2_score += 3

        # MPW code lines: 5-hex-digit Loc + 4-hex-digit SLoc + tab-delimited source
        if re.match(r'^[0-9A-Fa-f]{5}\s+[0-9A-Fa-f]{4}\s', stripped):
            mpw_score += 3

        # MPW EQU lines: leading spaces + two 4-hex groups + tab
        if re.match(r'^\s+[0-9A-Fa-f]{4}\s+[0-9A-Fa-f]{4}\s+\t', line):
            mpw_score += 2

        # MPW characteristic: tab-indented source with assembler mnemonics
        if '\t' in line and re.search(r'\t[A-Z]\w+:\s', line):
            mpw_score += 1

        # Stop early if we have a confident detection
        if v2_score >= 6 or mpw_score >= 6:
            break

    if v2_score > mpw_score and v2_score >= 3:
        return ListingFormat.ASMIIGS_V2
    if mpw_score > v2_score and mpw_score >= 3:
        return ListingFormat.MPW_V12

    return ListingFormat.UNKNOWN


# Regex for AsmIIgs v2.0.0 lines with code
_V2_CODE_RE = re.compile(
    r'^\s*(\d+)'             # Line number
    r'\s\s'                  # Two spaces
    r'([0-9A-Fa-f]{6})'     # 6-digit hex address
    r'\s'                    # Space
    r'((?:[0-9A-Fa-f]{2}\s)*)'  # Object bytes (each "XX ")
    r'\s*'                   # Remaining padding
    r'(.*)$'                 # Source statement
)

# Regex for AsmIIgs v2.0.0 lines without code (directives, comments, equates)
_V2_NOCODE_RE = re.compile(
    r'^\s*(\d+)'             # Line number
    r'\s{2,}'                # Two or more spaces
    r'(.*)$'                 # Source statement (after all the spacing)
)

# Regex for AsmIIgs v2.0.0 continuation lines (> 4 bytes)
_V2_CONTINUATION_RE = re.compile(
    r'^\s{7}'                # 7 spaces (no line number)
    r'([0-9A-Fa-f]{6})'     # Address
    r'\s'
    r'((?:[0-9A-Fa-f]{2}\s)*)'  # Bytes
)

# Regex for MPW v1.2 lines with code (Loc + SLoc + object code)
_MPW_CODE_RE = re.compile(
    r'^([0-9A-Fa-f]{5})'    # Loc (5 hex digits)
    r'\s+'
    r'([0-9A-Fa-f]{4})'     # SLoc (4 hex digits)
    r'\s+'
    r'((?:[0-9A-Fa-f]{2}\s?)+?)'  # Object code bytes
    r'\s+'
    r'(?:([0-9A-Fa-f]{5})\s+)?'   # Optional branch target address
    r'(\d)'                  # Cycle count (T)
    r'\s*'
    r'(\d)?'                 # Optional memory mode (M)
    r'\s*'
    r'\t(.*)$'               # Tab + source
)

# Regex for MPW v1.2 equate lines (blank Loc, SLoc has value)
_MPW_EQU_RE = re.compile(
    r'^\s+'                  # Blank Loc area
    r'([0-9A-Fa-f]{4})'     # High word
    r'\s+'
    r'([0-9A-Fa-f]{4})'     # Low word
    r'\s+'
    r'\t(.*)$'               # Tab + source
)

# Regex for MPW v1.2 no-code lines (blank everything, just source)
_MPW_NOCODE_RE = re.compile(
    r'^\s{30,}'              # Lots of leading spaces
    r'\t(.*)$'               # Tab + source
)

# Header/footer patterns to skip
_SKIP_PATTERNS = [
    re.compile(r'^AsmIIgs\s+v'),           # v2 header
    re.compile(r'^\d{4}-\d{2}-\d{2}'),     # v2 date line
    re.compile(r'^MPW\s+II[Gg]S\s+Assembler'),  # MPW header
    re.compile(r'^Copyright\s+Apple'),      # MPW copyright
    re.compile(r'^Loc\s+SLoc'),            # MPW column headers
    re.compile(r'^Assembly\s+complete'),    # Footer
    re.compile(r'^\s*Lines\s+assembled'),   # Footer
    re.compile(r'^\s*Errors:'),             # Footer
    re.compile(r'^\s*Warnings:'),           # Footer
    re.compile(r'^Elapsed\s+time'),         # MPW footer
    re.compile(r'^###\s+(Warning|Error)'),  # MPW warning/error
    re.compile(r'^\*{5}\s+(Error|Warning)'),  # v2 error/warning
    re.compile(r'^\f'),                     # Form feed (page break)
    re.compile(r'^Symbol\s+Table'),         # Symbol table header
    re.compile(r'^={5,}'),                  # Separator line
]


def _should_skip_line(line: str) -> bool:
    """Check if a line is a header, footer, or other non-code line to skip."""
    stripped = line.strip()
    if not stripped:
        return True
    for pattern in _SKIP_PATTERNS:
        if pattern.match(stripped):
            return True
    return False


def _parse_v2_lines(lines: list[str], result: LstParseResult):
    """Parse AsmIIgs v2.0.0 format listing lines."""
    for line in lines:
        if _should_skip_line(line):
            continue

        result.lines_parsed += 1

        # Try code line first (has address and object bytes)
        m = _V2_CODE_RE.match(line)
        if m:
            line_num = int(m.group(1))
            address = int(m.group(2), 16)
            source = m.group(4).rstrip()

            # Extract label
            label = _extract_label_from_source(source)
            if label:
                result.symbols[address] = label
                result.all_symbols.append(LstSymbol(
                    name=label, address=address,
                    symbol_type='label', source_line=line_num
                ))

            # Extract comment
            comment = _extract_comment(source)
            if comment and address not in result.comments:
                result.comments[address] = comment

            continue

        # Try continuation line (no line number, just address + bytes)
        m = _V2_CONTINUATION_RE.match(line)
        if m:
            result.lines_parsed += 1
            continue

        # Try no-code line (directives, equates, comments)
        m = _V2_NOCODE_RE.match(line)
        if m:
            line_num = int(m.group(1))
            source = m.group(2).rstrip()

            # Check for label with EQU/SET
            label = _extract_label_from_source(source)
            if label:
                upper_source = source.upper()
                if 'EQU' in upper_source or 'SET' in upper_source or 'GEQU' in upper_source:
                    value = _parse_equ_value(source)
                    if value is not None:
                        result.equates[label] = value
                        result.all_symbols.append(LstSymbol(
                            name=label, address=value,
                            symbol_type='equ' if 'EQU' in upper_source else 'set',
                            source_line=line_num
                        ))
                elif 'PROC' in source.upper():
                    result.all_symbols.append(LstSymbol(
                        name=label, address=0,
                        symbol_type='proc', source_line=line_num
                    ))
                elif 'ENTRY' in source.upper():
                    # ENTRY directive - label is the operand, not the first token
                    entry_match = re.search(r'\bENTRY\s+(\w+)', source, re.IGNORECASE)
                    if entry_match:
                        entry_name = entry_match.group(1)
                        result.all_symbols.append(LstSymbol(
                            name=entry_name, address=0,
                            symbol_type='entry', source_line=line_num
                        ))

            continue


def _parse_mpw_lines(lines: list[str], result: LstParseResult):
    """Parse MPW IIGS Assembler v1.2 format listing lines."""
    for line in lines:
        if _should_skip_line(line):
            continue

        result.lines_parsed += 1

        # Try code line (has Loc, SLoc, object code)
        m = _MPW_CODE_RE.match(line)
        if m:
            loc = int(m.group(1), 16)
            source = m.group(7).rstrip()

            # Extract label (MPW labels end with ':')
            label = _extract_label_from_source(source)
            if label:
                result.symbols[loc] = label
                result.all_symbols.append(LstSymbol(
                    name=label, address=loc,
                    symbol_type='label', source_line=0
                ))

            # Extract comment
            comment = _extract_comment(source)
            if comment and loc not in result.comments:
                result.comments[loc] = comment

            continue

        # Try equate line (blank Loc, value in SLoc fields)
        m = _MPW_EQU_RE.match(line)
        if m:
            high_word = int(m.group(1), 16)
            low_word = int(m.group(2), 16)
            value = (high_word << 16) | low_word
            source = m.group(3).rstrip()

            label = _extract_label_from_source(source)
            if label:
                result.equates[label] = value
                result.all_symbols.append(LstSymbol(
                    name=label, address=value,
                    symbol_type='equ', source_line=0
                ))

            continue

        # Try no-code line
        m = _MPW_NOCODE_RE.match(line)
        if m:
            # Just skip - these are comments and directives
            continue


def parse_listing(text: str, format_hint: Optional[ListingFormat] = None) -> LstParseResult:
    """Parse a listing file and extract symbols, comments, and equates.

    Args:
        text: The full text content of the listing file.
        format_hint: Optional format hint. If None, auto-detects.

    Returns:
        LstParseResult with extracted data.
    """
    result = LstParseResult()

    if format_hint:
        result.format_detected = format_hint
    else:
        result.format_detected = detect_format(text)

    # Normalize line endings (handle \r\n, \r, \n)
    text = text.replace('\r\n', '\n').replace('\r', '\n')
    lines = text.split('\n')

    if result.format_detected == ListingFormat.ASMIIGS_V2:
        _parse_v2_lines(lines, result)
    elif result.format_detected == ListingFormat.MPW_V12:
        _parse_mpw_lines(lines, result)
    else:
        # Unknown format: try both parsers, keep the one with better results
        result_v2 = LstParseResult(format_detected=ListingFormat.ASMIIGS_V2)
        _parse_v2_lines(lines, result_v2)

        result_mpw = LstParseResult(format_detected=ListingFormat.MPW_V12)
        _parse_mpw_lines(lines, result_mpw)

        # Pick the parser that extracted more meaningful data
        v2_quality = len(result_v2.symbols) + len(result_v2.equates)
        mpw_quality = len(result_mpw.symbols) + len(result_mpw.equates)

        if mpw_quality > v2_quality:
            return result_mpw
        elif v2_quality > 0:
            return result_v2
        elif result_mpw.lines_parsed > result_v2.lines_parsed:
            return result_mpw
        else:
            return result_v2

    return result


def parse_listing_file(path: str | Path,
                       format_hint: Optional[ListingFormat] = None) -> LstParseResult:
    """Parse a listing file from disk.

    Args:
        path: Path to the .lst file.
        format_hint: Optional format hint. If None, auto-detects.

    Returns:
        LstParseResult with extracted data.

    Raises:
        FileNotFoundError: If the file doesn't exist.
        IOError: If the file can't be read.
    """
    path = Path(path)
    # Try UTF-8 first, fall back to latin-1 (handles classic Mac files)
    try:
        text = path.read_text(encoding='utf-8')
    except UnicodeDecodeError:
        text = path.read_text(encoding='latin-1')

    return parse_listing(text, format_hint)
