"""Disassembly view widget for 65816 code display.

Enhanced with annotation support for entry point labels,
data structure references, and hardware register names.

Uses hw_registers module for comprehensive I/O register tooltips.

=== UNIFIED PRESENTATION STYLE GUIDE ===

This module follows a consistent visual style for code listings:

FONT STYLES:
  - Regular: Default code, mnemonics, operands
  - Bold: Headers (file/section), entry point labels
  - Italic: Auto-generated comments (I/O, toolbox, mode)

STRUCTURAL HEADERS (High-level organization):
  - File Headers: Amber/orange background, bright orange bold text
    - Double-line decorators (═════)
    - Represents component/source file boundaries
    - Most prominent visual element

  - Section Headers: Teal/cyan background, bright cyan bold text
    - Single-line decorators (─────)
    - Represents logical sections within components
    - Less prominent than file headers

CODE ELEMENTS:
  Addresses (navigation):
    - Green (#64B464) - consistent navigation reference

  Mnemonics (instruction types):
    - Default: Blue (#82B4E6) - standard instructions
    - Branch: Orange (#E6B464) - BRA, BEQ, BNE, etc. (control flow)
    - Call/Jump: Purple (#B482E6) - JSR, JSL, JMP (subroutines)
    - Return: Purple (#B482E6) - RTS, RTL, RTI (function boundaries)
    - Data: Muted gray (#9696B4) - DB, DW, etc. (non-executable)

  Operands (data references):
    - Immediate: Tan (#DCB48C) - literal values (#$00)
    - Address: Light green (#B4DCB4) - memory references ($C000)
    - Symbol: Gold (#DCC88C) - resolved names (MyFunction)
    - Default: Light gray (#C8C8C8) - unresolved

COMMENTS (annotations):
  AI-Generated:
    - High confidence: Bright green (#50E678) - trusted AI comments
    - Low confidence: Bright yellow (#E6C850) - needs review

  Auto-Generated:
    - I/O Register: Tan (#B4A078) - hardware register access
    - Toolbox Call: Light purple (#A08CC8) - tool invocations
    - Processor Mode: Cyan (#8CC8B4) - M/X flag changes
    - Code Idiom: Olive (#AAAA8C) - recognized patterns
    - Pattern: Light blue (#8CAAC8) - structural patterns
    - OS Call: Salmon (#C8A08C) - OS/kernel calls

  User/Manual:
    - Default gray (#787878) - user-entered comments

LABELS (code markers):
  - Entry Points: Orange (#FFB464), bold - function entries
  - Regular Labels: Yellow (#E6C864) - code labels

BACKGROUNDS (state indicators):
  - Cursor line: Dark blue (#3C5078)
  - Entry point: Dark amber (#37282E)
  - Branch target: Dark green (#2D372D)
  - Alternating: Subtle gray (#232326)
"""

import re
from typing import Optional, TYPE_CHECKING
from PySide6.QtWidgets import (
    QAbstractScrollArea, QWidget, QVBoxLayout, QHBoxLayout, QToolTip,
    QMenu, QInputDialog, QApplication, QLineEdit, QPushButton,
    QCheckBox, QLabel
)
from PySide6.QtCore import Qt, Signal, QRect, QPoint, QSize
from PySide6.QtGui import (
    QPainter, QFont, QFontMetrics, QColor, QPen, QBrush,
    QKeyEvent, QMouseEvent, QWheelEvent, QPaintEvent, QResizeEvent
)

from ...core.disasm import Disassembler, DisasmLine, OPCODES
from ...core.hw_registers import get_register, HWRegister

if TYPE_CHECKING:
    from ...core.annotations import RomAnnotations
    from ...core.toolbox_md_parser import ToolboxDocumentation


class DisasmViewWidget(QAbstractScrollArea):
    """
    A disassembly view widget showing 65816 code.

    Features:
    - Virtual scrolling for large code regions
    - Syntax highlighting for mnemonics, operands, addresses
    - Branch target highlighting
    - Click-to-navigate on branches/jumps
    - Symbol display
    """

    address_clicked = Signal(int)  # Emitted when user clicks an address
    branch_clicked = Signal(int)   # Emitted when user clicks a branch target
    region_classified = Signal(int, int, str, str)  # (start, end, type_name, label)
    ai_annotation_requested = Signal(int, int)  # (start_addr, end_addr) for AI annotation
    search_requested = Signal()  # Emitted when user presses Ctrl+F
    search_result = Signal(int, int)  # Emitted when search completes (match_index, total_matches)

    # Color scheme (matches hex view dark theme)
    COLORS = {
        'background': QColor(30, 30, 30),
        'background_alt': QColor(35, 35, 38),   # Alternating row for readability
        'address': QColor(100, 180, 100),
        'bytes': QColor(90, 90, 100),
        'mnemonic': QColor(130, 180, 230),      # Blue for mnemonics
        'mnemonic_branch': QColor(230, 180, 100),  # Orange for branches
        'mnemonic_call': QColor(180, 130, 230),    # Purple for calls
        'mnemonic_data': QColor(150, 150, 180),    # Muted for data directives
        'operand': QColor(200, 200, 200),
        'operand_addr': QColor(180, 220, 180),  # Green for addresses
        'operand_imm': QColor(220, 180, 140),   # Tan for immediates
        'operand_symbol': QColor(220, 200, 140),  # Gold for resolved symbols
        'comment': QColor(120, 120, 120),
        'comment_ai': QColor(80, 230, 120),     # Bright green for AI comments
        'comment_ai_low_conf': QColor(230, 200, 80),  # Bright yellow for low confidence AI
        'comment_auto_io': QColor(180, 160, 120),  # Tan for auto I/O register comments
        'comment_auto_toolbox': QColor(160, 140, 200),  # Purple-ish for auto toolbox call comments
        'comment_auto_mode': QColor(140, 200, 180),  # Cyan-ish for processor mode comments
        'comment_auto_idiom': QColor(170, 170, 140),  # Muted olive for idiom comments
        'comment_auto_pattern': QColor(140, 170, 200),  # Light blue for pattern comments
        'comment_auto_os': QColor(200, 160, 140),  # Salmon for OS call comments
        'label': QColor(230, 200, 100),         # Yellow for labels
        'entry_point': QColor(255, 180, 100),   # Orange for entry point labels
        'cursor': QColor(60, 80, 120),
        'search_match': QColor(80, 70, 40),       # Subtle amber for search matches
        'search_current': QColor(120, 100, 40),   # Brighter amber for the current match
        'branch_target': QColor(45, 55, 50),    # Subtle highlight for targets
        'entry_point_bg': QColor(55, 45, 38),   # Subtle bg for entry points
        'separator': QColor(50, 50, 55),
        'gutter': QColor(40, 40, 45),           # Left gutter area
        # Section headers - bright cyan/teal for high visibility
        'section_header_bg': QColor(25, 60, 70),      # Dark teal background
        'section_header_text': QColor(80, 220, 240),  # Bright cyan text
        'section_header_line': QColor(40, 140, 160),  # Cyan accent line
        # File headers - warm amber/orange for clear distinction
        'file_header_bg': QColor(70, 50, 25),         # Dark amber background
        'file_header_text': QColor(255, 180, 80),     # Bright orange text
        'file_header_line': QColor(180, 120, 40),     # Orange accent line
        'function_boundary': QColor(60, 60, 80),  # Line between functions
    }

    # Instruction categories for coloring
    BRANCH_MNEMONICS = {'BRA', 'BRL', 'BEQ', 'BNE', 'BCC', 'BCS', 'BPL', 'BMI', 'BVC', 'BVS'}
    CALL_MNEMONICS = {'JSR', 'JSL', 'JMP', 'JML'}
    RETURN_MNEMONICS = {'RTS', 'RTL', 'RTI'}

    def __init__(self, parent=None):
        super().__init__(parent)

        # Data
        self._data: Optional[bytes] = None
        self._base_address: int = 0
        self._disasm: Disassembler = Disassembler()
        self._lines: list[DisasmLine] = []

        # Annotations for entry points, registers, etc.
        self._annotations: Optional["RomAnnotations"] = None

        # Toolbox documentation for rich function info
        self._toolbox_docs: dict[str, "ToolboxDocumentation"] = {}

        # View state
        self._cursor_line: int = 0
        self._show_bytes: bool = True

        # Search state — match offsets are indices into self._lines.
        self._search_matches: list[int] = []   # line indices that match
        self._current_match_index: int = -1
        self._search_text: str = ""

        # Font setup
        self._font = QFont("Consolas", 10)
        if not QFontMetrics(self._font).horizontalAdvance("W"):
            self._font = QFont("Courier New", 10)
        self._font.setStyleHint(QFont.Monospace)
        self.setFont(self._font)

        # Bold font for headers and entry points
        self._font_bold = QFont(self._font)
        self._font_bold.setBold(True)

        # Italic font for auto-generated comments
        self._font_italic = QFont(self._font)
        self._font_italic.setItalic(True)

        # Bold italic for special emphasis
        self._font_bold_italic = QFont(self._font)
        self._font_bold_italic.setBold(True)
        self._font_bold_italic.setItalic(True)

        # Metrics
        self._char_width: int = 0
        self._char_height: int = 0
        self._line_height: int = 0
        self._update_metrics()

        # Setup
        self.setFocusPolicy(Qt.StrongFocus)
        self.setMouseTracking(True)
        self.viewport().setAutoFillBackground(False)

    def _update_metrics(self):
        """Recalculate dimensions based on font."""
        fm = QFontMetrics(self._font)
        self._char_width = fm.horizontalAdvance('0')
        self._char_height = fm.height()
        self._line_height = self._char_height + 2
        self._update_scrollbars()

    def _update_scrollbars(self):
        """Update scrollbar ranges.

        Scrollbar tracks code line indices. Section headers and wrapped
        comments add extra visual height but don't affect line indexing.
        """
        if not self._lines:
            self.verticalScrollBar().setRange(0, 0)
            return

        # Count visible code lines (approximate)
        # Account for section headers and wrapped comments by reducing visible count
        visible_code_lines = self.viewport().height() // self._line_height
        visible_code_lines = max(1, visible_code_lines - 4)  # Buffer for headers/wrapping

        self.verticalScrollBar().setRange(0, max(0, len(self._lines) - visible_code_lines))
        self.verticalScrollBar().setPageStep(visible_code_lines)

    def set_data(self, data: bytes, base_address: int = 0):
        """Set the data to disassemble."""
        self._data = data
        self._base_address = base_address
        self._cursor_line = 0
        self._disassemble()
        self._update_scrollbars()
        self.viewport().update()

    def set_disassembler(self, disasm: Disassembler):
        """Set a custom disassembler (with symbols, etc.)."""
        self._disasm = disasm
        if self._data:
            self._disassemble()
            self.viewport().update()

    def set_annotations(self, annotations: "RomAnnotations"):
        """Set annotations for rich display of entry points and registers."""
        self._annotations = annotations
        if self._lines:
            self._apply_annotations()
            self.viewport().update()

    def set_toolbox_documentation(self, docs: dict[str, "ToolboxDocumentation"]):
        """Set toolbox documentation for rich function info display.

        Args:
            docs: Dictionary mapping component names to ToolboxDocumentation.
        """
        self._toolbox_docs = docs
        if self._lines:
            self._apply_annotations()
            self.viewport().update()

    def _get_toolbox_entry_at(self, address: int):
        """Get toolbox entry point info at address.

        Returns (ToolboxDocumentation, ToolboxEntryPoint) or (None, None).
        """
        for doc in self._toolbox_docs.values():
            ep = doc.get_entry_point_at(address)
            if ep:
                return (doc, ep)
        return (None, None)

    def _get_toolbox_function_info(self, address: int):
        """Get function signature info for address range.

        Returns (ToolboxDocumentation, FunctionSignature) or (None, None).
        """
        for doc in self._toolbox_docs.values():
            # Check if address is in this component's range
            start, end = doc.address_range
            if start <= address <= end:
                # Find matching function by looking at entry points
                for func in doc.functions:
                    # Functions might be at specific offsets
                    return (doc, func)
        return (None, None)

    def _apply_annotations(self):
        """Apply annotation labels to disassembled lines."""
        for line in self._lines:
            # Priority 1: Check toolbox documentation entry points
            doc, tb_ep = self._get_toolbox_entry_at(line.address)
            if tb_ep:
                line.label = tb_ep.name
                if tb_ep.purpose and not line.comment:
                    line.comment = tb_ep.purpose[:50]  # Truncate long purposes
                continue

            # Priority 2: Check ROM annotations entry points
            if self._annotations:
                ep = self._annotations.get_rich_entry_point_at(line.address)
                if ep:
                    line.label = ep.name

                # Check for hardware register in operand
                if line.branch_target is not None:
                    reg = self._annotations.get_hardware_register_at(line.branch_target)
                    if reg:
                        line.comment = reg.name

    def _disassemble(self):
        """Disassemble the current data."""
        if not self._data:
            self._lines = []
            return

        # First pass: find branch targets
        self._disasm.branch_targets.clear()
        self._lines = self._disasm.disassemble_range(
            self._data, self._base_address
        )

        # Second pass: mark branch targets
        for line in self._lines:
            line.is_branch_target = line.address in self._disasm.branch_targets

        # Third pass: apply annotations (entry points, registers)
        self._apply_annotations()

        # Fourth pass: apply stored comments (from AI annotations, etc.)
        # This ensures comments persist when switching banks
        for line in self._lines:
            stored_comment = self._disasm.comments.get(line.address, "")
            stored_source = self._disasm.comment_sources.get(line.address, "")
            if stored_comment:
                line.comment = stored_comment
                line.comment_source = stored_source

    def refresh_comments(self):
        """Refresh comments from disassembler into cached lines.

        Call this after adding comments via disasm.set_comment() to update
        the display without full re-disassembly.
        """
        if not self._disasm or not self._lines:
            return

        for line in self._lines:
            # Update comment from disassembler's dictionary
            new_comment = self._disasm.comments.get(line.address, "")
            new_source = self._disasm.comment_sources.get(line.address, "")
            if new_comment:
                line.comment = new_comment
                line.comment_source = new_source

        self.viewport().update()

    def goto_address(self, address: int):
        """Scroll to show the given address."""
        for i, line in enumerate(self._lines):
            if line.address >= address:
                self._cursor_line = i
                self.verticalScrollBar().setValue(max(0, i - 5))  # Show context
                self.viewport().update()
                return

    def set_show_bytes(self, show: bool):
        """Toggle display of raw bytes."""
        self._show_bytes = show
        self.viewport().update()

    # ------------------------------------------------------------------
    # Search
    # ------------------------------------------------------------------

    def _line_search_text(self, line: "DisasmLine") -> str:
        """Build the searchable text for a single disassembly line."""
        parts = [
            f"${line.address:06X}",
            line.mnemonic or "",
            line.operand or "",
            line.label or "",
            line.comment or "",
        ]
        return " ".join(parts)

    def search(self, text: str, case_sensitive: bool = False) -> int:
        """Search the disassembly for text or an address.

        Matches against each line's address, mnemonic, operand, label and
        comment. A query like ``$FF1234``, ``FF1234`` or ``JSR`` all work.

        Args:
            text: The text to search for.
            case_sensitive: Whether the match is case-sensitive.

        Returns:
            Number of matching lines.
        """
        self._search_matches.clear()
        self._current_match_index = -1
        self._search_text = text

        if not self._lines or not text:
            self.viewport().update()
            self.search_result.emit(0, 0)
            return 0

        needle = text if case_sensitive else text.lower()
        # Normalise a "$" / "0x" prefixed hex address query so a bare
        # "FF1234" also matches the rendered "$FF1234".
        needle_alt = needle.lstrip("$").replace("0x", "")

        for i, line in enumerate(self._lines):
            haystack = self._line_search_text(line)
            if not case_sensitive:
                haystack = haystack.lower()
            if needle in haystack or (needle_alt and needle_alt in haystack):
                self._search_matches.append(i)

        self._current_match_index = 0 if self._search_matches else -1

        if self._search_matches:
            self._goto_match(self._current_match_index)

        self.viewport().update()
        self.search_result.emit(
            self._current_match_index + 1 if self._current_match_index >= 0 else 0,
            len(self._search_matches),
        )
        return len(self._search_matches)

    def _goto_match(self, match_index: int) -> None:
        """Scroll to a match (by index into self._search_matches)."""
        if not (0 <= match_index < len(self._search_matches)):
            return
        line_idx = self._search_matches[match_index]
        self._cursor_line = line_idx
        self.verticalScrollBar().setValue(max(0, line_idx - 5))
        self.viewport().update()
        if 0 <= line_idx < len(self._lines):
            self.address_clicked.emit(self._lines[line_idx].address)

    def find_next(self) -> bool:
        """Navigate to the next search match."""
        if not self._search_matches:
            return False
        self._current_match_index = (
            self._current_match_index + 1
        ) % len(self._search_matches)
        self._goto_match(self._current_match_index)
        self.search_result.emit(
            self._current_match_index + 1, len(self._search_matches)
        )
        return True

    def find_previous(self) -> bool:
        """Navigate to the previous search match."""
        if not self._search_matches:
            return False
        self._current_match_index = (
            self._current_match_index - 1
        ) % len(self._search_matches)
        self._goto_match(self._current_match_index)
        self.search_result.emit(
            self._current_match_index + 1, len(self._search_matches)
        )
        return True

    def clear_search(self) -> None:
        """Clear search results."""
        self._search_matches.clear()
        self._current_match_index = -1
        self._search_text = ""
        self.viewport().update()
        self.search_result.emit(0, 0)

    def get_search_match_count(self) -> int:
        """Get the number of search matches."""
        return len(self._search_matches)

    def get_current_match_index(self) -> int:
        """Get the current match index (0-based), or -1 if no matches."""
        return self._current_match_index

    def _wrap_text(self, text: str, max_chars: int) -> list[str]:
        """Wrap text into lines of max_chars length, breaking at word boundaries."""
        if len(text) <= max_chars:
            return [text]

        lines = []
        remaining = text

        while remaining:
            if len(remaining) <= max_chars:
                lines.append(remaining)
                break

            # Find a good break point (space, comma, etc.)
            break_point = max_chars
            for i in range(max_chars, max(0, max_chars - 15), -1):
                if i < len(remaining) and remaining[i] in ' ,;:-/':
                    break_point = i + 1
                    break

            lines.append(remaining[:break_point].rstrip())
            remaining = remaining[break_point:].lstrip()

        return lines if lines else [text]

    def _get_file_header_height(self, header: str) -> int:
        """Calculate the pixel height needed for a file header (may wrap)."""
        if not header:
            return 0
        import re

        viewport_width = self.viewport().width()
        gutter_width = self._char_width * 2
        text_area_width = viewport_width - gutter_width - 40
        chars_per_line = max(60, int(text_area_width / self._char_width) - 6)

        processed = re.sub(r'([.!?:])(\s*)([A-Z])', r'\1\n\3', header)
        processed = re.sub(r'\s+-\s+', '\n', processed)

        raw_lines = processed.split('\n')
        total_lines = 0

        for raw_line in raw_lines:
            raw_line = raw_line.strip()
            if not raw_line:
                continue
            remaining = raw_line
            while remaining:
                if len(remaining) <= chars_per_line:
                    total_lines += 1
                    break
                split_pos = remaining.rfind(' ', 0, chars_per_line)
                if split_pos <= 0:
                    split_pos = chars_per_line
                total_lines += 1
                remaining = remaining[split_pos:].lstrip()

        # File headers have more padding than section headers
        top_padding = 12
        bottom_padding = 12
        return (self._line_height * max(1, total_lines)) + top_padding + bottom_padding

    def _get_section_header_height(self, header: str) -> int:
        """Calculate the pixel height needed for a section header (may wrap)."""
        if not header:
            return 0
        import re

        # Calculate available width for text
        viewport_width = self.viewport().width()
        gutter_width = self._char_width * 2
        text_area_width = viewport_width - gutter_width - 40
        chars_per_line = max(60, int(text_area_width / self._char_width) - 6)

        # Pre-process: add line breaks after sentences (same as rendering)
        processed = re.sub(r'([.!?:])(\s*)([A-Z])', r'\1\n\3', header)
        processed = re.sub(r'\s+-\s+', '\n', processed)

        # Count lines (split on newlines, then wrap each)
        raw_lines = processed.split('\n')
        total_lines = 0

        for raw_line in raw_lines:
            raw_line = raw_line.strip()
            if not raw_line:
                continue
            # Count wrapped lines for this raw line
            remaining = raw_line
            while remaining:
                if len(remaining) <= chars_per_line:
                    total_lines += 1
                    break
                split_pos = remaining.rfind(' ', 0, chars_per_line)
                if split_pos <= 0:
                    split_pos = chars_per_line
                total_lines += 1
                remaining = remaining[split_pos:].lstrip()

        # Height with padding
        top_padding = 8
        bottom_padding = 10
        return (self._line_height * max(1, total_lines)) + top_padding + bottom_padding

    def _calculate_line_height(self, line: "DisasmLine", max_comment_chars: int) -> int:
        """Calculate how many visual rows a line needs (for wrapped comments)."""
        comment_text = line.label or line.comment or ""
        if not comment_text or len(comment_text) <= max_comment_chars:
            return 1
        wrapped = self._wrap_text(comment_text, max_comment_chars)
        return len(wrapped)

    # Data directive mnemonics (DB, DW, etc.)
    DATA_MNEMONICS = {'DB', 'DW', 'DL', 'DC', 'DS', 'HEX', '.BYTE', '.WORD', '.LONG'}

    def paintEvent(self, event: QPaintEvent):
        """Paint the disassembly view."""
        if not self._lines:
            painter = QPainter(self.viewport())
            painter.fillRect(event.rect(), self.COLORS['background'])
            painter.setPen(self.COLORS['comment'])
            painter.drawText(10, 30, "No data to disassemble")
            return

        painter = QPainter(self.viewport())
        painter.setFont(self._font)

        viewport_width = self.viewport().width()
        viewport_height = self.viewport().height()

        # Background
        painter.fillRect(event.rect(), self.COLORS['background'])

        # Column positions - compact layout to maximize comment space
        # Gutter | Address | Bytes (optional) | Mnemonic | Operand | Comments
        gutter_width = int(self._char_width * 2)
        addr_col = gutter_width
        addr_width = int(self._char_width * 8)      # "$FF0000 " = 8 chars
        bytes_col = addr_col + addr_width
        bytes_width = int(self._char_width * 10) if self._show_bytes else 0  # "XX XX XX " = 9-10 chars
        mnem_col = bytes_col + bytes_width
        mnem_width = int(self._char_width * 4)      # "LDA " = 4 chars max
        operand_col = mnem_col + mnem_width
        operand_width = int(self._char_width * 14)  # "$E10000,X" = ~12 chars typical
        comment_col = operand_col + operand_width   # Comments start right after operand

        # Calculate visible range
        first_line = self.verticalScrollBar().value()
        max_lines_to_render = viewport_height // self._line_height + 10

        y = 0
        visible_line_count = 0
        for line_idx in range(first_line, min(first_line + max_lines_to_render, len(self._lines))):
            if y > viewport_height:
                break

            line = self._lines[line_idx]

            # Check for file header at this address (more prominent than section headers)
            file_header = self._disasm.file_headers.get(line.address, "")
            if file_header:
                # Calculate available width for text (with margins)
                text_area_width = viewport_width - gutter_width - 40
                chars_per_line = max(60, int(text_area_width / self._char_width) - 6)

                # Pre-process: add line breaks for readability
                import re
                processed_header = re.sub(r'([.!?:])(\s*)([A-Z])', r'\1\n\3', file_header)
                processed_header = re.sub(r'\s+-\s+', '\n', processed_header)

                raw_lines = processed_header.split('\n')
                wrapped_lines = []

                for raw_line in raw_lines:
                    raw_line = raw_line.strip()
                    if not raw_line:
                        continue
                    remaining = raw_line
                    while remaining:
                        if len(remaining) <= chars_per_line:
                            wrapped_lines.append(remaining)
                            break
                        split_pos = remaining.rfind(' ', 0, chars_per_line)
                        if split_pos <= 0:
                            split_pos = chars_per_line
                        wrapped_lines.append(remaining[:split_pos].rstrip())
                        remaining = remaining[split_pos:].lstrip()

                num_lines = max(1, len(wrapped_lines))
                top_padding = 12
                bottom_padding = 12
                header_height = (self._line_height * num_lines) + top_padding + bottom_padding

                # Amber/orange background for file headers (high visibility)
                painter.fillRect(QRect(0, y, viewport_width, header_height),
                                self.COLORS['file_header_bg'])

                # Top accent line (thicker for file headers)
                painter.setPen(QPen(self.COLORS['file_header_line'], 3))
                painter.drawLine(gutter_width, y + 4, viewport_width - 10, y + 4)

                # Use bold font for file header text
                painter.setFont(self._font_bold)
                painter.setPen(self.COLORS['file_header_text'])
                painter.drawText(int(gutter_width + 4), y + top_padding + self._char_height - 2, "═════")

                # Draw each line of text (bold)
                text_y = y + top_padding + self._char_height
                for i, text_line in enumerate(wrapped_lines):
                    if text_line:
                        indent = "      " if i > 0 else "═════ "
                        painter.drawText(int(gutter_width + 4), text_y, f"{indent}{text_line}")
                    text_y += self._line_height

                # Restore normal font
                painter.setFont(self._font)

                # Bottom accent line
                painter.setPen(QPen(self.COLORS['file_header_line'], 2))
                painter.drawLine(gutter_width, y + header_height - 5,
                               viewport_width - 10, y + header_height - 5)

                y += header_height
                visible_line_count = 0

            # Check for section header at this address
            section_header = self._disasm.section_headers.get(line.address, "")
            if section_header:
                # Calculate available width for text (with margins)
                text_area_width = viewport_width - gutter_width - 40
                chars_per_line = max(60, int(text_area_width / self._char_width) - 6)

                # Pre-process: add line breaks after sentences for readability
                import re
                # Add newline after period/colon followed by space and capital letter
                processed_header = re.sub(r'([.!?:])(\s*)([A-Z])', r'\1\n\3', section_header)
                # Also break on " - " (em-dash style separators)
                processed_header = re.sub(r'\s+-\s+', '\n', processed_header)

                # First split on explicit newlines to preserve formatting
                raw_lines = processed_header.split('\n')
                wrapped_lines = []

                for raw_line in raw_lines:
                    raw_line = raw_line.strip()
                    if not raw_line:
                        continue  # Skip empty lines from processing
                    # Word-wrap each line if needed
                    remaining = raw_line
                    while remaining:
                        if len(remaining) <= chars_per_line:
                            wrapped_lines.append(remaining)
                            break
                        # Find last space within limit
                        split_pos = remaining.rfind(' ', 0, chars_per_line)
                        if split_pos <= 0:
                            split_pos = chars_per_line
                        wrapped_lines.append(remaining[:split_pos].rstrip())
                        remaining = remaining[split_pos:].lstrip()

                # Calculate total header height with padding
                num_lines = max(1, len(wrapped_lines))
                top_padding = 8
                bottom_padding = 10
                header_height = (self._line_height * num_lines) + top_padding + bottom_padding

                # Teal/cyan background for section headers
                painter.fillRect(QRect(0, y, viewport_width, header_height),
                                self.COLORS['section_header_bg'])

                # Top accent line
                painter.setPen(QPen(self.COLORS['section_header_line'], 2))
                painter.drawLine(gutter_width, y + 3, viewport_width - 10, y + 3)

                # Use bold font for section header text
                painter.setFont(self._font_bold)
                painter.setPen(self.COLORS['section_header_text'])
                painter.drawText(int(gutter_width + 4), y + top_padding + self._char_height - 2, "─────")

                # Draw each line of text (bold)
                text_y = y + top_padding + self._char_height
                for i, text_line in enumerate(wrapped_lines):
                    if text_line:  # Skip drawing empty strings but preserve spacing
                        indent = "      " if i > 0 else "───── "
                        painter.drawText(int(gutter_width + 4), text_y, f"{indent}{text_line}")
                    text_y += self._line_height

                # Restore normal font
                painter.setFont(self._font)

                # Bottom accent line
                painter.setPen(QPen(self.COLORS['section_header_line'], 1))
                painter.drawLine(gutter_width, y + header_height - 4,
                               viewport_width - 10, y + header_height - 4)

                y += header_height
                visible_line_count = 0  # Reset alternation after headers

            # Determine row background
            is_entry_point = self._annotations and self._annotations.get_rich_entry_point_at(line.address)

            # Is this line a search match? (current match gets the brighter tint)
            is_search_match = line_idx in self._search_matches
            is_current_match = (
                is_search_match
                and self._current_match_index >= 0
                and self._search_matches[self._current_match_index] == line_idx
            )

            # Base background: alternating rows
            if line_idx == self._cursor_line:
                row_bg = self.COLORS['cursor']
            elif is_current_match:
                row_bg = self.COLORS['search_current']
            elif is_search_match:
                row_bg = self.COLORS['search_match']
            elif is_entry_point:
                row_bg = self.COLORS['entry_point_bg']
            elif line.is_branch_target:
                row_bg = self.COLORS['branch_target']
            elif visible_line_count % 2 == 1:
                row_bg = self.COLORS['background_alt']
            else:
                row_bg = None

            if row_bg:
                painter.fillRect(QRect(gutter_width, y, viewport_width - gutter_width, self._line_height), row_bg)

            # Gutter (left margin)
            painter.fillRect(QRect(0, y, gutter_width, self._line_height), self.COLORS['gutter'])

            # Draw function boundary marker for RTS/RTL/RTI
            if line.mnemonic in self.RETURN_MNEMONICS:
                painter.setPen(QPen(self.COLORS['function_boundary'], 1, Qt.DotLine))
                painter.drawLine(gutter_width, y + self._line_height - 1,
                               viewport_width, y + self._line_height - 1)

            # Address column
            painter.setPen(self.COLORS['address'])
            addr_str = f"${line.address:06X}"
            painter.drawText(int(addr_col), y + self._char_height, addr_str)

            # Raw bytes (optional)
            if self._show_bytes and line.bytes:
                painter.setPen(self.COLORS['bytes'])
                bytes_str = " ".join(f"{b:02X}" for b in line.bytes[:4])  # Max 4 bytes shown
                painter.drawText(int(bytes_col), y + self._char_height, bytes_str)

            # Vertical separator before mnemonic
            painter.setPen(self.COLORS['separator'])
            sep_x = int(mnem_col - self._char_width // 2)
            painter.drawLine(sep_x, y + 2, sep_x, y + self._line_height - 2)

            # Mnemonic (color-coded by type)
            mnem_upper = line.mnemonic.upper() if line.mnemonic else ""
            if mnem_upper in self.BRANCH_MNEMONICS:
                painter.setPen(self.COLORS['mnemonic_branch'])
            elif mnem_upper in self.CALL_MNEMONICS:
                painter.setPen(self.COLORS['mnemonic_call'])
            elif mnem_upper in self.RETURN_MNEMONICS:
                painter.setPen(self.COLORS['mnemonic_call'])
            elif mnem_upper in self.DATA_MNEMONICS:
                painter.setPen(self.COLORS['mnemonic_data'])
            else:
                painter.setPen(self.COLORS['mnemonic'])

            painter.drawText(int(mnem_col), y + self._char_height, line.mnemonic)

            # Operand (color-coded)
            if line.operand:
                # Check if operand contains a resolved symbol
                has_symbol = line.label or (line.branch_target and
                    self._disasm.symbols.get(line.branch_target))

                if line.operand.startswith('#'):
                    painter.setPen(self.COLORS['operand_imm'])
                elif has_symbol:
                    painter.setPen(self.COLORS['operand_symbol'])
                elif line.branch_target is not None:
                    painter.setPen(self.COLORS['operand_addr'])
                else:
                    painter.setPen(self.COLORS['operand'])

                painter.drawText(int(operand_col), y + self._char_height, line.operand)

            # Label AND/OR comment - show both if available
            label_text = line.label if line.label else ""
            comment_text = line.comment if line.comment else ""

            # Determine comment color and font based on source
            comment_color = self.COLORS['comment']
            comment_font = self._font  # Default to regular font
            if comment_text:
                if line.comment_source == "ai_low_confidence":
                    comment_color = self.COLORS['comment_ai_low_conf']
                elif line.comment_source == "ai":
                    comment_color = self.COLORS['comment_ai']
                elif line.comment_source == "auto_io":
                    comment_color = self.COLORS['comment_auto_io']
                    comment_font = self._font_italic  # Italic for auto-generated
                elif line.comment_source == "auto_toolbox":
                    comment_color = self.COLORS['comment_auto_toolbox']
                    comment_font = self._font_italic
                elif line.comment_source == "auto_mode":
                    comment_color = self.COLORS['comment_auto_mode']
                    comment_font = self._font_italic
                elif line.comment_source == "auto_idiom":
                    comment_color = self.COLORS['comment_auto_idiom']
                    comment_font = self._font_italic
                elif line.comment_source == "auto_pattern":
                    comment_color = self.COLORS['comment_auto_pattern']
                    comment_font = self._font_italic
                elif line.comment_source == "auto_os":
                    comment_color = self.COLORS['comment_auto_os']
                    comment_font = self._font_italic

            # Calculate available width for text
            available_width = viewport_width - int(comment_col) - self._char_width * 2
            max_chars_per_line = max(20, available_width // self._char_width)

            # Draw label if present (bold for entry points)
            if label_text:
                label_color = self.COLORS['entry_point'] if is_entry_point else self.COLORS['label']
                if is_entry_point:
                    painter.setFont(self._font_bold)
                painter.setPen(label_color)
                painter.drawText(int(comment_col), y + self._char_height, label_text)
                if is_entry_point:
                    painter.setFont(self._font)

                # If there's also a comment, draw it on the next line
                if comment_text:
                    y += self._line_height
                    # Draw background for comment line
                    if row_bg:
                        painter.fillRect(QRect(gutter_width, y,
                                             viewport_width - gutter_width, self._line_height), row_bg)
                    painter.fillRect(QRect(0, y, gutter_width, self._line_height),
                                   self.COLORS['gutter'])
                    painter.setFont(comment_font)
                    painter.setPen(comment_color)
                    wrapped_lines = self._wrap_text(comment_text, max_chars_per_line)
                    painter.drawText(int(comment_col), y + self._char_height, f"; {wrapped_lines[0]}")

                    # Draw any continuation lines
                    continuation_x = int(comment_col + self._char_width * 2)
                    for wrap_idx, wrap_line in enumerate(wrapped_lines[1:], 1):
                        wrap_y = y + self._line_height * wrap_idx
                        if row_bg:
                            painter.fillRect(QRect(gutter_width, wrap_y,
                                                 viewport_width - gutter_width, self._line_height), row_bg)
                        painter.fillRect(QRect(0, wrap_y, gutter_width, self._line_height),
                                       self.COLORS['gutter'])
                        painter.setPen(self.COLORS['separator'])
                        painter.drawText(int(comment_col), wrap_y + self._char_height, ";")
                        painter.setPen(comment_color)
                        painter.drawText(continuation_x, wrap_y + self._char_height, wrap_line)
                    painter.setFont(self._font)  # Restore default font
                    y += self._line_height * (len(wrapped_lines) - 1)

            elif comment_text:
                # No label, just draw comment with wrapping
                painter.setFont(comment_font)
                painter.setPen(comment_color)
                wrapped_lines = self._wrap_text(comment_text, max_chars_per_line)
                painter.drawText(int(comment_col), y + self._char_height, f"; {wrapped_lines[0]}")

                # Draw continuation lines
                continuation_x = int(comment_col + self._char_width * 2)
                for wrap_idx, wrap_line in enumerate(wrapped_lines[1:], 1):
                    wrap_y = y + self._line_height * wrap_idx
                    if row_bg:
                        painter.fillRect(QRect(gutter_width, wrap_y,
                                             viewport_width - gutter_width, self._line_height), row_bg)
                    painter.fillRect(QRect(0, wrap_y, gutter_width, self._line_height),
                                   self.COLORS['gutter'])
                    painter.setPen(self.COLORS['separator'])
                    painter.drawText(int(comment_col), wrap_y + self._char_height, ";")
                    painter.setPen(comment_color)
                    painter.drawText(continuation_x, wrap_y + self._char_height, wrap_line)
                painter.setFont(self._font)  # Restore default font

                # Account for extra lines
                extra_lines = len(wrapped_lines) - 1
                y += self._line_height * extra_lines

            y += self._line_height
            visible_line_count += 1

    def resizeEvent(self, event: QResizeEvent):
        """Handle resize."""
        super().resizeEvent(event)
        self._update_scrollbars()

    def mousePressEvent(self, event: QMouseEvent):
        """Handle mouse click for navigation."""
        if event.button() == Qt.LeftButton:
            line_idx = self._pos_to_line(event.pos())
            if 0 <= line_idx < len(self._lines):
                self._cursor_line = line_idx
                line = self._lines[line_idx]
                self.address_clicked.emit(line.address)

                # If clicking on a branch, navigate to target
                if line.branch_target is not None:
                    if event.modifiers() & Qt.ControlModifier:
                        self.branch_clicked.emit(line.branch_target)
                        self.goto_address(line.branch_target)

                self.viewport().update()

    def mouseMoveEvent(self, event: QMouseEvent):
        """Show tooltip with instruction info and annotations."""
        from romiigs.ui.themes import ThemeManager
        theme = ThemeManager.instance().colors
        entry_color = theme.warning            # was #FFB464 (orange)
        purpose_color = theme.success          # was #88CC88 (green)
        muted_color = theme.muted_foreground   # was #888
        reg_color = theme.diff_modified        # was #CCCC88 (gold)
        io_color = theme.warning               # was #FFCC44

        line_idx = self._pos_to_line(event.pos())
        if 0 <= line_idx < len(self._lines):
            line = self._lines[line_idx]
            tooltip_parts = [f"<b>{line.mnemonic}</b>"]

            # Check for toolbox entry point info
            doc, tb_ep = self._get_toolbox_entry_at(line.address)
            if tb_ep:
                tooltip_parts = [f"<b style='color:{entry_color}'>{tb_ep.name}</b>"]
                if tb_ep.entry_type:
                    tooltip_parts.append(f"<i>Type: {tb_ep.entry_type}</i>")
                if tb_ep.purpose:
                    tooltip_parts.append(f"<span style='color:{purpose_color}'>{tb_ep.purpose}</span>")
                if doc:
                    tooltip_parts.append(f"<span style='color:{muted_color}'>Component: {doc.component_name}</span>")

            # Check for rich entry point from ROM annotations
            elif self._annotations:
                ep = self._annotations.get_rich_entry_point_at(line.address)
                if ep:
                    tooltip_parts = [f"<b style='color:{entry_color}'>{ep.name}</b>"]
                    if ep.purpose:
                        tooltip_parts.append(f"<span style='color:{purpose_color}'>{ep.purpose}</span>")
                    if ep.inputs:
                        inputs_str = ", ".join(f"{k}={v}" for k, v in ep.inputs.items())
                        tooltip_parts.append(f"<b>Inputs:</b> {inputs_str}")
                    if ep.outputs:
                        outputs_str = ", ".join(f"{k}={v}" for k, v in ep.outputs.items())
                        tooltip_parts.append(f"<b>Outputs:</b> {outputs_str}")
                    if ep.component:
                        tooltip_parts.append(f"<span style='color:{muted_color}'>Component: {ep.component}</span>")
                else:
                    # Check for hardware register from annotations
                    if line.branch_target is not None:
                        reg = self._annotations.get_hardware_register_at(line.branch_target)
                        if reg:
                            tooltip_parts.append(f"<b style='color:{reg_color}'>{reg.name}</b>")
                            if reg.purpose:
                                tooltip_parts.append(f"{reg.purpose}")

            # Check for I/O register access in operand using hw_registers module
            io_reg = self._get_io_register_from_operand(line.operand)
            if io_reg:
                tooltip_parts.append(f"<b style='color:{io_color}'>{io_reg.name}</b> (${io_reg.address:04X})")
                tooltip_parts.append(f"<span style='color:{purpose_color}'>{io_reg.description}</span>")
                # Show bit fields
                if io_reg.bits:
                    tooltip_parts.append("<b>Bit Fields:</b>")
                    for bf in io_reg.bits[:4]:  # Limit to top 4
                        if bf.end_bit is not None:
                            tooltip_parts.append(f"  [{bf.end_bit}:{bf.bit}] {bf.name}: {bf.description}")
                        else:
                            tooltip_parts.append(f"  [{bf.bit}] {bf.name}: {bf.description}")
                if io_reg.notes:
                    tooltip_parts.append(f"<i style='color:{muted_color}'>{io_reg.notes[:80]}...</i>" if len(io_reg.notes) > 80 else f"<i style='color:{muted_color}'>{io_reg.notes}</i>")

            if line.branch_target is not None:
                tooltip_parts.append(f"Target: ${line.branch_target:06X}")
                tooltip_parts.append("<i>Ctrl+Click to follow</i>")

            # Get opcode info
            if line.bytes:
                opcode = OPCODES.get(line.bytes[0])
                if opcode:
                    tooltip_parts.append(f"Cycles: {opcode.cycles}")

            QToolTip.showText(event.globalPosition().toPoint(), "<br>".join(tooltip_parts), self)

    def contextMenuEvent(self, event):
        """Show context menu for region classification and navigation."""
        if not self._lines:
            return

        line_idx = self._pos_to_line(event.pos())
        if line_idx < 0 or line_idx >= len(self._lines):
            return

        line = self._lines[line_idx]
        start_addr = line.address
        end_addr = start_addr + max(len(line.bytes), 1)

        # Rely on the app-wide QMenu styling from ThemeManager so this
        # context menu tracks Ctrl+T along with the rest of the UI.
        menu = QMenu(self)

        header = menu.addAction(
            f"${start_addr:06X} — {line.mnemonic} {line.operand}")
        header.setEnabled(False)
        menu.addSeparator()

        # Navigation actions
        if line.branch_target is not None:
            follow_action = menu.addAction(
                f"Follow Branch to ${line.branch_target:06X}")
            follow_action.triggered.connect(
                lambda: self._follow_branch(line.branch_target))
            menu.addSeparator()

        # AI Annotation action
        ai_action = menu.addAction("AI Annotate This Function...")
        ai_action.triggered.connect(
            lambda: self._request_ai_annotation(line.address))
        menu.addSeparator()

        # Copy actions
        copy_action = menu.addAction("Copy as Assembly")
        copy_action.triggered.connect(
            lambda: self._copy_line_as_assembly(line))

        menu.addSeparator()

        mark_menu = menu.addMenu("Mark As...")
        region_types = [
            ("Code", "CODE"),
            ("Data (Bytes)", "DATA_BYTE"),
            ("Data (Words)", "DATA_WORD"),
            ("Data (Long)", "DATA_LONG"),
            ("String (ASCII)", "STRING_ASCII"),
            ("String (C)", "STRING_C"),
            ("Fill", "FILL"),
            ("Table (Jump)", "TABLE_JUMP"),
            ("Table (Data)", "TABLE_DATA"),
        ]
        for display_name, type_name in region_types:
            action = mark_menu.addAction(display_name)
            action.triggered.connect(
                lambda checked, t=type_name: self.region_classified.emit(
                    start_addr, end_addr, t, ""))

        menu.addSeparator()
        label_action = menu.addAction("Set Label...")
        label_action.triggered.connect(
            lambda: self._set_region_label(start_addr, end_addr))

        clear_action = menu.addAction("Clear Classification")
        clear_action.triggered.connect(
            lambda: self.region_classified.emit(
                start_addr, end_addr, "CLEAR", ""))

        menu.exec_(event.globalPos())

    def _follow_branch(self, target: int):
        """Follow a branch/jump target."""
        self.branch_clicked.emit(target)
        self.goto_address(target)

    def _request_ai_annotation(self, address: int):
        """Request AI annotation for the function containing this address.

        Finds function boundaries by scanning for RTS/RTL/RTI and emits
        the ai_annotation_requested signal with the range.
        """
        if not self._lines:
            return

        # Find the line index for this address
        line_idx = -1
        for i, line in enumerate(self._lines):
            if line.address == address:
                line_idx = i
                break

        if line_idx < 0:
            return

        # Scan backward for function start (entry point or after RTS/RTL/RTI)
        start_idx = line_idx
        for i in range(line_idx - 1, -1, -1):
            prev_line = self._lines[i]
            # Check for entry point
            if self._annotations and self._annotations.get_rich_entry_point_at(prev_line.address):
                start_idx = i
                break
            # Check for return instruction (function boundary)
            if prev_line.mnemonic in self.RETURN_MNEMONICS:
                start_idx = i + 1
                break
            start_idx = i

        # Scan forward for function end (RTS/RTL/RTI)
        end_idx = line_idx
        for i in range(line_idx, len(self._lines)):
            curr_line = self._lines[i]
            end_idx = i
            if curr_line.mnemonic in self.RETURN_MNEMONICS:
                break

        start_addr = self._lines[start_idx].address
        end_line = self._lines[end_idx]
        end_addr = end_line.address + max(len(end_line.bytes), 1)

        self.ai_annotation_requested.emit(start_addr, end_addr)

    def _copy_line_as_assembly(self, line: DisasmLine):
        """Copy a disassembly line as formatted assembly text."""
        if self._disasm:
            text = self._disasm.format_line(line, show_bytes=False)
        else:
            parts = []
            if line.label:
                parts.append(f"{line.label}:")
            if line.operand:
                parts.append(f"        {line.mnemonic:<5}{line.operand}")
            else:
                parts.append(f"        {line.mnemonic}")
            if line.comment:
                parts.append(f"  ; {line.comment}")
            text = "\n".join(parts) if line.label else "".join(parts)

        clipboard = QApplication.clipboard()
        if clipboard:
            clipboard.setText(text)

    def _set_region_label(self, start_addr: int, end_addr: int):
        """Prompt user for a region label and emit classification."""
        label, ok = QInputDialog.getText(
            self, "Set Region Label",
            f"Label for ${start_addr:06X}-${end_addr:06X}:")
        if ok and label:
            self.region_classified.emit(start_addr, end_addr, "LABEL", label)

    def _pos_to_line(self, pos: QPoint) -> int:
        """Convert widget position to line index, accounting for headers.

        File and section headers can wrap to multiple lines, so we need to
        track cumulative offset when converting y position to line index.
        """
        first_line = self.verticalScrollBar().value()
        target_y = pos.y()
        cumulative_y = 0

        for line_idx in range(first_line, len(self._lines)):
            line = self._lines[line_idx]

            # Check if this line has a file header
            file_header = self._disasm.file_headers.get(line.address, "")
            if file_header:
                cumulative_y += self._get_file_header_height(file_header)

            # Check if this line has a section header
            section_header = self._disasm.section_headers.get(line.address, "")
            if section_header:
                cumulative_y += self._get_section_header_height(section_header)

            # Check if we've reached the target position
            if cumulative_y + self._line_height > target_y:
                return line_idx

            cumulative_y += self._line_height  # Code line height

        # Past the end
        return len(self._lines) - 1 if self._lines else 0

    def wheelEvent(self, event: QWheelEvent):
        """Handle mouse wheel scrolling."""
        delta = event.angleDelta().y()
        if delta > 0:
            self.verticalScrollBar().setValue(self.verticalScrollBar().value() - 3)
        else:
            self.verticalScrollBar().setValue(self.verticalScrollBar().value() + 3)
        event.accept()

    def keyPressEvent(self, event: QKeyEvent):
        """Handle keyboard navigation."""
        if not self._lines:
            return

        key = event.key()
        modifiers = event.modifiers()

        # Handle Ctrl+F for search
        if modifiers & Qt.ControlModifier and key == Qt.Key_F:
            self.search_requested.emit()
            return

        if key == Qt.Key_Up:
            self._cursor_line = max(0, self._cursor_line - 1)
        elif key == Qt.Key_Down:
            self._cursor_line = min(len(self._lines) - 1, self._cursor_line + 1)
        elif key == Qt.Key_PageUp:
            lines = self.viewport().height() // self._line_height
            self._cursor_line = max(0, self._cursor_line - lines)
        elif key == Qt.Key_PageDown:
            lines = self.viewport().height() // self._line_height
            self._cursor_line = min(len(self._lines) - 1, self._cursor_line + lines)
        elif key == Qt.Key_Home:
            self._cursor_line = 0
        elif key == Qt.Key_End:
            self._cursor_line = len(self._lines) - 1
        elif key == Qt.Key_Return or key == Qt.Key_Enter:
            # Follow branch/jump
            if self._lines and self._lines[self._cursor_line].branch_target is not None:
                target = self._lines[self._cursor_line].branch_target
                self.branch_clicked.emit(target)
                self.goto_address(target)
        elif key == Qt.Key_B:
            # Toggle bytes display
            self._show_bytes = not self._show_bytes
        else:
            super().keyPressEvent(event)
            return

        # Ensure cursor is visible
        visible_start = self.verticalScrollBar().value()
        visible_lines = self.viewport().height() // self._line_height

        if self._cursor_line < visible_start:
            self.verticalScrollBar().setValue(self._cursor_line)
        elif self._cursor_line >= visible_start + visible_lines:
            self.verticalScrollBar().setValue(self._cursor_line - visible_lines + 1)

        self.viewport().update()

        # Emit address
        if self._lines:
            self.address_clicked.emit(self._lines[self._cursor_line].address)

    def sizeHint(self) -> QSize:
        """Return preferred size."""
        return QSize(500, 400)

    def minimumSizeHint(self) -> QSize:
        """Return minimum size."""
        return QSize(300, 200)

    def get_line_at_address(self, address: int) -> Optional[DisasmLine]:
        """Get the disassembly line at an address."""
        for line in self._lines:
            if line.address == address:
                return line
        return None

    def get_visible_range(self) -> tuple[int, int]:
        """Get the address range currently visible."""
        if not self._lines:
            return (0, 0)

        first_line = self.verticalScrollBar().value()
        visible_lines = self.viewport().height() // self._line_height

        start_addr = self._lines[first_line].address if first_line < len(self._lines) else 0
        end_idx = min(first_line + visible_lines, len(self._lines) - 1)
        end_addr = self._lines[end_idx].address if end_idx >= 0 else 0

        return (start_addr, end_addr)

    def _get_io_register_from_operand(self, operand: str) -> Optional[HWRegister]:
        """Extract I/O register address from operand and look up in hw_registers.

        Parses operand strings like "$C036", "$00C029", "LDA $C000,X" to find
        Apple IIGS I/O register addresses ($C000-$C0FF) and returns the
        corresponding HWRegister with full documentation.

        Args:
            operand: The operand string from the disassembly line

        Returns:
            HWRegister if an I/O address is found, None otherwise
        """
        if not operand:
            return None

        # Pattern to match I/O addresses: $C0xx or $00C0xx (with bank prefix)
        # Also handles indexed addressing like $C000,X or $C000,Y
        io_patterns = [
            r'\$(?:00)?C0([0-9A-Fa-f]{2})',  # $C0xx or $00C0xx
            r'\$([0-9A-Fa-f]{4,6})',          # Full addresses like $E0C034
        ]

        for pattern in io_patterns:
            match = re.search(pattern, operand)
            if match:
                addr_str = match.group(1)
                if len(addr_str) == 2:
                    # Just the low byte after $C0
                    io_addr = 0xC000 + int(addr_str, 16)
                else:
                    # Full address - check if it's in I/O range
                    full_addr = int(addr_str, 16)
                    # Handle bank-prefixed addresses like $E0C034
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
                    return reg

        return None


class DisasmSearchBar(QWidget):
    """Search bar widget for the disassembly view.

    Mirrors :class:`romiigs.ui.editor.hex_view.HexSearchBar` for a
    consistent find idiom across the two center editors, but searches
    text/addresses in the rendered listing (mnemonics, operands, labels,
    comments and addresses) rather than raw bytes.
    """

    def __init__(self, disasm_view: "DisasmViewWidget", parent=None):
        super().__init__(parent)
        self._disasm_view = disasm_view

        layout = QHBoxLayout(self)
        layout.setContentsMargins(5, 2, 5, 2)
        layout.setSpacing(5)

        # Search input
        self._search_input = QLineEdit()
        self._search_input.setPlaceholderText(
            "Find in disassembly (text or $address)"
        )
        self._search_input.returnPressed.connect(self._on_search)
        layout.addWidget(self._search_input, stretch=1)

        # Case sensitive checkbox
        self._case_sensitive = QCheckBox("Aa")
        self._case_sensitive.setToolTip("Case sensitive")
        self._case_sensitive.setFixedWidth(40)
        layout.addWidget(self._case_sensitive)

        # Navigation buttons
        self._prev_btn = QPushButton("<")
        self._prev_btn.setFixedWidth(30)
        self._prev_btn.setToolTip("Previous match (Shift+F3)")
        self._prev_btn.clicked.connect(self._on_prev)
        layout.addWidget(self._prev_btn)

        self._next_btn = QPushButton(">")
        self._next_btn.setFixedWidth(30)
        self._next_btn.setToolTip("Next match (F3)")
        self._next_btn.clicked.connect(self._on_next)
        layout.addWidget(self._next_btn)

        # Results label
        self._results_label = QLabel("")
        self._results_label.setFixedWidth(80)
        layout.addWidget(self._results_label)

        # Close button
        self._close_btn = QPushButton("X")
        self._close_btn.setFixedWidth(25)
        self._close_btn.setToolTip("Close search (Esc)")
        self._close_btn.clicked.connect(self._on_close)
        layout.addWidget(self._close_btn)

        # Connect to disasm view search result signal
        self._disasm_view.search_result.connect(self._on_search_result)

        # Hide initially
        self.hide()

    def show_and_focus(self):
        """Show the search bar and focus the input."""
        self.show()
        self._search_input.setFocus()
        self._search_input.selectAll()

    def _on_search(self):
        """Perform search."""
        pattern = self._search_input.text()
        case_sensitive = self._case_sensitive.isChecked()
        self._disasm_view.search(pattern, case_sensitive)

    def _on_next(self):
        """Go to next match."""
        if not self._disasm_view.find_next():
            # No matches yet — try a fresh search of the current text.
            self._on_search()

    def _on_prev(self):
        """Go to previous match."""
        self._disasm_view.find_previous()

    def _on_close(self):
        """Close search bar."""
        self._disasm_view.clear_search()
        self.hide()

    def _on_search_result(self, current: int, total: int):
        """Update results label."""
        if total == 0:
            from romiigs.ui.themes import ThemeManager
            self._results_label.setText("No matches")
            self._results_label.setStyleSheet(
                f"color: {ThemeManager.instance().colors.error};"
            )
        else:
            self._results_label.setText(f"{current}/{total}")
            self._results_label.setStyleSheet("")

    def keyPressEvent(self, event: QKeyEvent):
        """Handle keyboard shortcuts."""
        if event.key() == Qt.Key_Escape:
            self._on_close()
        elif event.key() == Qt.Key_F3:
            if event.modifiers() & Qt.ShiftModifier:
                self._on_prev()
            else:
                self._on_next()
        else:
            super().keyPressEvent(event)
