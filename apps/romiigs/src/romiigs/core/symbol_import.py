"""Symbol Import from Assembly Listing Files.

Parses assembly listing files (.lst) to extract symbols, labels,
and equates for use in the disassembly view.

Supports:
- AsmIIgs listing format
- MPW IIgs Asm listing format
- Generic label extraction
- Symbol table parsing
- Cross-reference sections

Source files from System 6 can be parsed to extract all defined symbols.
"""

import re
from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Optional, Iterator


class SymbolType(Enum):
    """Type of symbol."""
    CODE = auto()         # Code label (function entry)
    DATA = auto()         # Data label
    EQU = auto()          # Equate (constant)
    EXTERNAL = auto()     # External reference
    LOCAL = auto()        # Local label (within function)
    MACRO = auto()        # Macro definition
    SEGMENT = auto()      # Segment name


class SymbolSource(Enum):
    """Source of symbol definition."""
    LISTING = auto()      # From .lst file
    EQUATES = auto()      # From equates file (.equ, .aii)
    MAP = auto()          # From linker map file
    USER = auto()         # User-defined
    AUTO = auto()         # Auto-generated


@dataclass
class Symbol:
    """A symbol definition."""
    name: str
    address: int
    symbol_type: SymbolType = SymbolType.CODE
    source: SymbolSource = SymbolSource.LISTING
    size: int = 0         # Size in bytes (if known)
    segment: str = ""     # Segment name
    source_file: str = "" # Source file reference
    line_number: int = 0  # Line in source file
    comment: str = ""     # Associated comment

    def __hash__(self):
        return hash((self.name, self.address))

    def __eq__(self, other):
        if isinstance(other, Symbol):
            return self.name == other.name and self.address == other.address
        return False


@dataclass
class SymbolTable:
    """Collection of symbols with lookup methods."""
    symbols: dict[str, Symbol] = field(default_factory=dict)
    by_address: dict[int, list[Symbol]] = field(default_factory=dict)

    def add(self, symbol: Symbol) -> None:
        """Add a symbol to the table."""
        self.symbols[symbol.name] = symbol
        if symbol.address not in self.by_address:
            self.by_address[symbol.address] = []
        if symbol not in self.by_address[symbol.address]:
            self.by_address[symbol.address].append(symbol)

    def get_by_name(self, name: str) -> Optional[Symbol]:
        """Get symbol by name."""
        return self.symbols.get(name)

    def get_by_address(self, address: int) -> list[Symbol]:
        """Get all symbols at an address."""
        return self.by_address.get(address, [])

    def get_primary_symbol(self, address: int) -> Optional[Symbol]:
        """Get the primary (first defined) symbol at an address."""
        symbols = self.get_by_address(address)
        if symbols:
            # Prefer CODE over DATA over EQU
            for sym_type in [SymbolType.CODE, SymbolType.DATA, SymbolType.EQU]:
                for sym in symbols:
                    if sym.symbol_type == sym_type:
                        return sym
            return symbols[0]
        return None

    def merge(self, other: 'SymbolTable', overwrite: bool = False) -> int:
        """Merge another symbol table into this one.

        Args:
            other: Symbol table to merge.
            overwrite: If True, overwrite existing symbols.

        Returns:
            Number of symbols added.
        """
        added = 0
        for name, symbol in other.symbols.items():
            if name not in self.symbols or overwrite:
                self.add(symbol)
                added += 1
        return added

    def __len__(self) -> int:
        return len(self.symbols)

    def __iter__(self) -> Iterator[Symbol]:
        return iter(self.symbols.values())


# ============================================================================
# Listing File Parsers
# ============================================================================

class ListingParser:
    """Base class for listing file parsers."""

    def parse(self, content: str, source_file: str = "") -> SymbolTable:
        """Parse listing content and extract symbols.

        Args:
            content: Listing file content.
            source_file: Source file path for reference.

        Returns:
            SymbolTable with extracted symbols.
        """
        raise NotImplementedError


class AsmIIgsListingParser(ListingParser):
    """Parser for AsmIIgs listing files."""

    # Pattern for labeled lines: "   1  FC0000 A9 00       LABEL    LDA #$00"
    # Line format: line_num address bytes label mnemonic operand
    LABELED_LINE = re.compile(
        r'^\s*(\d+)\s+'                    # Line number
        r'([0-9A-Fa-f]{6})\s+'             # Address (6 hex digits)
        r'([0-9A-Fa-f\s]{0,12})\s+'        # Bytes (up to 4 bytes)
        r'(\w+)\s+'                        # Label
        r'(\w+)'                           # Mnemonic
    )

    # Pattern for EQU definitions: "   5                    SYMBOL   EQU $1234"
    EQU_LINE = re.compile(
        r'^\s*(\d+)\s+'                    # Line number
        r'\s{6,}\s+'                       # No address
        r'(\w+)\s+'                        # Symbol name
        r'(?:EQU|=)\s+'                    # EQU or =
        r'\$?([0-9A-Fa-f]+)'               # Value
    )

    # Pattern for label-only lines: "   3  FC0000           LABEL"
    LABEL_ONLY = re.compile(
        r'^\s*(\d+)\s+'                    # Line number
        r'([0-9A-Fa-f]{6})\s+'             # Address
        r'\s{0,12}\s+'                     # No bytes
        r'(\w+)\s*$'                       # Label only
    )

    # Pattern for symbol table entries
    SYMBOL_ENTRY = re.compile(
        r'^(\w+)\s+'                       # Symbol name
        r'([0-9A-Fa-f]{2}):([0-9A-Fa-f]{4})' # Bank:Address
    )

    def parse(self, content: str, source_file: str = "") -> SymbolTable:
        """Parse AsmIIgs listing file."""
        table = SymbolTable()
        in_symbol_table = False
        current_segment = ""

        for line_num, line in enumerate(content.splitlines(), 1):
            # Check for symbol table section
            if "Symbol Table" in line or "SYMBOL TABLE" in line:
                in_symbol_table = True
                continue

            if in_symbol_table:
                # Parse symbol table entries
                match = self.SYMBOL_ENTRY.match(line.strip())
                if match:
                    name = match.group(1)
                    bank = int(match.group(2), 16)
                    addr = int(match.group(3), 16)
                    full_addr = (bank << 16) | addr
                    symbol = Symbol(
                        name=name,
                        address=full_addr,
                        symbol_type=SymbolType.CODE,
                        source=SymbolSource.LISTING,
                        source_file=source_file,
                        line_number=line_num,
                    )
                    table.add(symbol)
                continue

            # Check for segment directive
            if "SEG " in line or "SEGMENT" in line:
                seg_match = re.search(r"SEG\w*\s+'?(\w+)'?", line)
                if seg_match:
                    current_segment = seg_match.group(1)

            # Try to match labeled instruction line
            match = self.LABELED_LINE.match(line)
            if match:
                addr = int(match.group(2), 16)
                label = match.group(4)
                mnemonic = match.group(5)

                # Determine symbol type
                sym_type = SymbolType.CODE
                if mnemonic.upper() in ("DC", "DS", "DCB", "DW", "DL", "ASC", "STR"):
                    sym_type = SymbolType.DATA

                symbol = Symbol(
                    name=label,
                    address=addr,
                    symbol_type=sym_type,
                    source=SymbolSource.LISTING,
                    segment=current_segment,
                    source_file=source_file,
                    line_number=line_num,
                )
                table.add(symbol)
                continue

            # Try to match EQU definition
            match = self.EQU_LINE.match(line)
            if match:
                name = match.group(2)
                value = int(match.group(3), 16)
                symbol = Symbol(
                    name=name,
                    address=value,
                    symbol_type=SymbolType.EQU,
                    source=SymbolSource.LISTING,
                    source_file=source_file,
                    line_number=line_num,
                )
                table.add(symbol)
                continue

            # Try to match label-only line
            match = self.LABEL_ONLY.match(line)
            if match:
                addr = int(match.group(2), 16)
                label = match.group(3)
                symbol = Symbol(
                    name=label,
                    address=addr,
                    symbol_type=SymbolType.CODE,
                    source=SymbolSource.LISTING,
                    segment=current_segment,
                    source_file=source_file,
                    line_number=line_num,
                )
                table.add(symbol)

        return table


class EquatesFileParser(ListingParser):
    """Parser for equates files (.equ, .aii with EQUSECT/EQUDS)."""

    # Pattern for EQU: "SYMBOL   EQU  $1234" or "SYMBOL = $1234"
    EQU_PATTERN = re.compile(
        r'^(\w+)\s+(?:EQU|=)\s+\$?([0-9A-Fa-f]+)',
        re.IGNORECASE
    )

    # Pattern for EQUSECT: "EQUSECT $C000"
    EQUSECT_PATTERN = re.compile(
        r'^\s*EQUSECT\s+\$([0-9A-Fa-f]+)',
        re.IGNORECASE
    )

    # Pattern for EQUDS: "SYMBOL   EQUDS.B 1" or "SYMBOL   EQUDS *"
    EQUDS_PATTERN = re.compile(
        r'^(\w+)\s+EQUDS(?:\.([BWLA]))?\s+(\*|\d+)',
        re.IGNORECASE
    )

    # Pattern for EQUORG: "EQUORG E1_VARS+$78"
    EQUORG_PATTERN = re.compile(
        r'^\s*EQUORG\s+(.+)$',
        re.IGNORECASE
    )

    def parse(self, content: str, source_file: str = "") -> SymbolTable:
        """Parse equates file."""
        table = SymbolTable()
        equsect_base = 0
        equsect_offset = 0
        in_equsect = False

        for line_num, line in enumerate(content.splitlines(), 1):
            # Strip comments
            if ';' in line:
                line = line[:line.index(';')]
            if '*' in line and not line.strip().startswith('*'):
                # Avoid stripping EQUDS * lines
                pass
            line = line.strip()
            if not line or line.startswith('*'):
                continue

            # Check for EQUSECT
            match = self.EQUSECT_PATTERN.match(line)
            if match:
                equsect_base = int(match.group(1), 16)
                equsect_offset = 0
                in_equsect = True
                continue

            # Check for ENDSECT
            if line.upper().startswith('ENDSECT'):
                in_equsect = False
                continue

            # Check for EQUORG (sets offset within EQUSECT)
            match = self.EQUORG_PATTERN.match(line)
            if match:
                # Parse expression - simplified, just handle base+offset
                expr = match.group(1).strip()
                if '+' in expr:
                    parts = expr.split('+')
                    # Try to parse offset
                    offset_str = parts[-1].strip()
                    if offset_str.startswith('$'):
                        equsect_offset = int(offset_str[1:], 16)
                continue

            # Check for EQUDS (in EQUSECT mode)
            if in_equsect:
                match = self.EQUDS_PATTERN.match(line)
                if match:
                    name = match.group(1)
                    size_type = match.group(2) or 'B'
                    size_val = match.group(3)

                    # Calculate address
                    addr = equsect_base + equsect_offset

                    # Calculate size increment
                    if size_val == '*':
                        increment = 0  # Just defines address, no increment
                    else:
                        count = int(size_val)
                        type_sizes = {'B': 1, 'W': 2, 'L': 3, 'A': 2}
                        increment = count * type_sizes.get(size_type.upper(), 1)

                    symbol = Symbol(
                        name=name,
                        address=addr,
                        symbol_type=SymbolType.DATA,
                        source=SymbolSource.EQUATES,
                        size=increment,
                        source_file=source_file,
                        line_number=line_num,
                    )
                    table.add(symbol)

                    if increment > 0:
                        equsect_offset += increment
                    continue

            # Check for regular EQU
            match = self.EQU_PATTERN.match(line)
            if match:
                name = match.group(1)
                value = int(match.group(2), 16)
                symbol = Symbol(
                    name=name,
                    address=value,
                    symbol_type=SymbolType.EQU,
                    source=SymbolSource.EQUATES,
                    source_file=source_file,
                    line_number=line_num,
                )
                table.add(symbol)

        return table


class SymFileParser(ListingParser):
    """Parser for ROM symbol files (.sym format).

    Supports formats like:
    - FF/3400    TwainInit              ; Main initialization entry point
    - C000       KBD                    ; Keyboard data
    - E1/0F6D    TwainE1Data            ; 66 bytes of data
    """

    # Pattern for bank/address format: "FF/3400    SymbolName    ; comment"
    BANK_ADDR_PATTERN = re.compile(
        r'^([0-9A-Fa-f]{2})/([0-9A-Fa-f]{4})\s+'  # Bank/Address
        r'(\w+)'                                   # Symbol name
        r'(?:\s+;\s*(.*))?$'                       # Optional comment
    )

    # Pattern for 4-digit address: "C000       SymbolName    ; comment"
    SHORT_ADDR_PATTERN = re.compile(
        r'^([0-9A-Fa-f]{4})\s+'                    # 4-digit address
        r'(\w+)'                                   # Symbol name
        r'(?:\s+;\s*(.*))?$'                       # Optional comment
    )

    # Pattern for 6-digit address: "E10000     SymbolName    ; comment"
    LONG_ADDR_PATTERN = re.compile(
        r'^([0-9A-Fa-f]{6})\s+'                    # 6-digit address
        r'(\w+)'                                   # Symbol name
        r'(?:\s+;\s*(.*))?$'                       # Optional comment
    )

    def parse(self, content: str, source_file: str = "") -> SymbolTable:
        """Parse ROM symbol file."""
        table = SymbolTable()
        current_section = ""

        for line_num, line in enumerate(content.splitlines(), 1):
            line = line.strip()

            # Skip empty lines and pure comment lines
            if not line or line.startswith(';'):
                # Check for section headers in comments
                if line.startswith('; ---') or line.startswith('; ==='):
                    continue
                if line.startswith('; ') and 'Bank' in line:
                    current_section = line[2:].strip()
                continue

            # Try bank/address format first
            match = self.BANK_ADDR_PATTERN.match(line)
            if match:
                bank = int(match.group(1), 16)
                addr = int(match.group(2), 16)
                full_addr = (bank << 16) | addr
                name = match.group(3)
                comment = match.group(4) or ""

                # Determine symbol type from context
                sym_type = self._infer_symbol_type(name, comment, full_addr)

                symbol = Symbol(
                    name=name,
                    address=full_addr,
                    symbol_type=sym_type,
                    source=SymbolSource.MAP,
                    source_file=source_file,
                    line_number=line_num,
                    comment=comment,
                    segment=current_section,
                )
                table.add(symbol)
                continue

            # Try long address format (6 digits)
            match = self.LONG_ADDR_PATTERN.match(line)
            if match:
                full_addr = int(match.group(1), 16)
                name = match.group(2)
                comment = match.group(3) or ""

                sym_type = self._infer_symbol_type(name, comment, full_addr)

                symbol = Symbol(
                    name=name,
                    address=full_addr,
                    symbol_type=sym_type,
                    source=SymbolSource.MAP,
                    source_file=source_file,
                    line_number=line_num,
                    comment=comment,
                    segment=current_section,
                )
                table.add(symbol)
                continue

            # Try short address format (4 digits, assumed bank $00 or $C0xx)
            match = self.SHORT_ADDR_PATTERN.match(line)
            if match:
                addr = int(match.group(1), 16)
                name = match.group(2)
                comment = match.group(3) or ""

                # Hardware registers are typically $C0xx
                if 0xC000 <= addr <= 0xCFFF:
                    full_addr = addr  # Keep as 16-bit for I/O
                else:
                    full_addr = addr  # Bank 0 assumed

                sym_type = self._infer_symbol_type(name, comment, full_addr)

                symbol = Symbol(
                    name=name,
                    address=full_addr,
                    symbol_type=sym_type,
                    source=SymbolSource.MAP,
                    source_file=source_file,
                    line_number=line_num,
                    comment=comment,
                    segment=current_section,
                )
                table.add(symbol)

        return table

    def _infer_symbol_type(self, name: str, comment: str, address: int) -> SymbolType:
        """Infer symbol type from name, comment, and address."""
        comment_lower = comment.lower()
        name_lower = name.lower()

        # Hardware registers
        if 0xC000 <= (address & 0xFFFF) <= 0xC0FF:
            return SymbolType.EQU

        # Data indicators
        if any(x in comment_lower for x in ['data', 'table', 'string', 'buffer', 'bytes']):
            return SymbolType.DATA
        if any(x in name_lower for x in ['data', 'table', 'string', 'buf']):
            return SymbolType.DATA

        # Vector indicators
        if any(x in comment_lower for x in ['vector', 'handler', 'entry point', 'routine']):
            return SymbolType.CODE
        if name.startswith('VEC_') or name.startswith('IRQ_'):
            return SymbolType.CODE

        return SymbolType.CODE


class MapFileParser(ListingParser):
    """Parser for linker map files."""

    # Pattern for segment entries
    SEGMENT_PATTERN = re.compile(
        r'^(\w+)\s+'                       # Segment name
        r'([0-9A-Fa-f]{2})/([0-9A-Fa-f]{4})\s+' # Start address
        r'([0-9A-Fa-f]{2})/([0-9A-Fa-f]{4})'    # End address
    )

    # Pattern for symbol entries in map
    SYMBOL_PATTERN = re.compile(
        r'^\s*(\w+)\s+'                    # Symbol name
        r'([0-9A-Fa-f]{2}):([0-9A-Fa-f]{4})' # Bank:Address
    )

    def parse(self, content: str, source_file: str = "") -> SymbolTable:
        """Parse linker map file."""
        table = SymbolTable()
        current_segment = ""

        for line_num, line in enumerate(content.splitlines(), 1):
            # Check for segment definition
            match = self.SEGMENT_PATTERN.match(line)
            if match:
                current_segment = match.group(1)
                continue

            # Check for symbol entry
            match = self.SYMBOL_PATTERN.match(line)
            if match:
                name = match.group(1)
                bank = int(match.group(2), 16)
                addr = int(match.group(3), 16)
                full_addr = (bank << 16) | addr

                symbol = Symbol(
                    name=name,
                    address=full_addr,
                    symbol_type=SymbolType.CODE,
                    source=SymbolSource.MAP,
                    segment=current_segment,
                    source_file=source_file,
                    line_number=line_num,
                )
                table.add(symbol)

        return table


# ============================================================================
# Symbol Import Manager
# ============================================================================

class SymbolImporter:
    """Manages symbol import from various file types."""

    def __init__(self):
        self.parsers = {
            '.lst': AsmIIgsListingParser(),
            '.list': AsmIIgsListingParser(),
            '.aii': EquatesFileParser(),
            '.equ': EquatesFileParser(),
            '.map': MapFileParser(),
            '.sym': SymFileParser(),
        }
        self.symbol_table = SymbolTable()

    def import_file(self, path: Path) -> int:
        """Import symbols from a file.

        Args:
            path: Path to file.

        Returns:
            Number of symbols imported.
        """
        suffix = path.suffix.lower()
        parser = self.parsers.get(suffix)

        if not parser:
            # Try to detect format from content
            parser = self._detect_parser(path)

        if not parser:
            return 0

        content = path.read_text(encoding='utf-8', errors='replace')
        new_table = parser.parse(content, str(path))
        return self.symbol_table.merge(new_table)

    def import_directory(self, directory: Path, recursive: bool = True) -> int:
        """Import symbols from all files in a directory.

        Args:
            directory: Directory to scan.
            recursive: If True, scan subdirectories.

        Returns:
            Total number of symbols imported.
        """
        total = 0
        pattern = "**/*" if recursive else "*"

        for suffix in self.parsers.keys():
            for path in directory.glob(f"{pattern}{suffix}"):
                if path.is_file():
                    total += self.import_file(path)

        return total

    def _detect_parser(self, path: Path) -> Optional[ListingParser]:
        """Detect parser from file content."""
        try:
            content = path.read_text(encoding='utf-8', errors='replace')
            first_lines = content[:2000].upper()

            if 'EQUSECT' in first_lines or 'EQUDS' in first_lines:
                return EquatesFileParser()
            if 'SYMBOL TABLE' in first_lines:
                return AsmIIgsListingParser()
            if 'EQU' in first_lines:
                return EquatesFileParser()

        except Exception:
            pass

        return None

    def get_symbol(self, name: str) -> Optional[Symbol]:
        """Get symbol by name."""
        return self.symbol_table.get_by_name(name)

    def get_symbols_at(self, address: int) -> list[Symbol]:
        """Get all symbols at an address."""
        return self.symbol_table.get_by_address(address)

    def get_label(self, address: int) -> Optional[str]:
        """Get the primary label for an address."""
        sym = self.symbol_table.get_primary_symbol(address)
        return sym.name if sym else None

    def clear(self) -> None:
        """Clear all imported symbols."""
        self.symbol_table = SymbolTable()

    def __len__(self) -> int:
        return len(self.symbol_table)


# ============================================================================
# Convenience Functions
# ============================================================================

def parse_listing_file(path: Path) -> SymbolTable:
    """Parse a listing file and return symbol table.

    Args:
        path: Path to listing file.

    Returns:
        SymbolTable with extracted symbols.
    """
    importer = SymbolImporter()
    importer.import_file(path)
    return importer.symbol_table


def parse_equates_file(path: Path) -> SymbolTable:
    """Parse an equates file and return symbol table.

    Args:
        path: Path to equates file.

    Returns:
        SymbolTable with extracted symbols.
    """
    parser = EquatesFileParser()
    content = path.read_text(encoding='utf-8', errors='replace')
    return parser.parse(content, str(path))


def import_system6_symbols(source_dir: Path) -> SymbolTable:
    """Import all symbols from System 6 source tree.

    Args:
        source_dir: Path to System 6 source (e.g., reference/original_601).

    Returns:
        Combined SymbolTable with all symbols.
    """
    importer = SymbolImporter()

    # Import from GSFirmware
    firmware_dir = source_dir / "GSFirmware"
    if firmware_dir.exists():
        importer.import_directory(firmware_dir)

    # Import from GSToolbox
    toolbox_dir = source_dir / "GSToolbox"
    if toolbox_dir.exists():
        importer.import_directory(toolbox_dir)

    return importer.symbol_table
