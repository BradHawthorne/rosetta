"""Hex view widget for displaying and editing binary data."""

import re
from typing import Optional, Callable, TYPE_CHECKING
from PySide6.QtWidgets import (
    QAbstractScrollArea, QWidget, QVBoxLayout, QHBoxLayout,
    QLabel, QScrollBar, QFrame, QToolTip, QLineEdit, QPushButton,
    QComboBox, QCheckBox, QMenu, QInputDialog
)
from PySide6.QtGui import QUndoStack, QUndoCommand
from PySide6.QtCore import Qt, Signal, QRect, QPoint, QSize, QTimer
from PySide6.QtGui import (
    QPainter, QFont, QFontMetrics, QColor, QPen, QBrush, QPolygon,
    QKeyEvent, QMouseEvent, QWheelEvent, QPaintEvent, QResizeEvent
)

if TYPE_CHECKING:
    from romiigs.core.annotations import RomAnnotations
    from romiigs.core.region_map import RegionMap


class ByteEditCommand(QUndoCommand):
    """Undo command for editing bytes in the hex view."""

    def __init__(self, hex_view: "HexViewWidget", offset: int, old_value: int, new_value: int):
        super().__init__(f"Edit byte at ${hex_view._base_address + offset:06X}")
        self._hex_view = hex_view
        self._offset = offset
        self._old_value = old_value
        self._new_value = new_value

    def redo(self):
        """Apply the edit."""
        if self._hex_view._data and 0 <= self._offset < len(self._hex_view._data):
            # Convert to bytearray if needed for modification
            if isinstance(self._hex_view._data, bytes):
                self._hex_view._data = bytearray(self._hex_view._data)
            self._hex_view._data[self._offset] = self._new_value
            self._hex_view.viewport().update()
            address = self._hex_view._base_address + self._offset
            self._hex_view.byte_modified.emit(address, self._new_value)
            # Broadcast as a range edit (count=1) so listeners that
            # care about any dirty bytes (e.g. disasm view, source
            # correlation) can refresh uniformly whether the user
            # edited one byte or many.
            self._hex_view.bytes_modified.emit(address, 1)

    def undo(self):
        """Reverse the edit."""
        if self._hex_view._data and 0 <= self._offset < len(self._hex_view._data):
            if isinstance(self._hex_view._data, bytes):
                self._hex_view._data = bytearray(self._hex_view._data)
            self._hex_view._data[self._offset] = self._old_value
            self._hex_view.viewport().update()
            address = self._hex_view._base_address + self._offset
            self._hex_view.byte_modified.emit(address, self._old_value)
            self._hex_view.bytes_modified.emit(address, 1)


class MultiByteEditCommand(QUndoCommand):
    """Undo command for editing multiple bytes at once."""

    def __init__(self, hex_view: "HexViewWidget", offset: int, old_bytes: bytes, new_bytes: bytes):
        super().__init__(f"Edit {len(new_bytes)} bytes at ${hex_view._base_address + offset:06X}")
        self._hex_view = hex_view
        self._offset = offset
        self._old_bytes = old_bytes
        self._new_bytes = new_bytes

    def redo(self):
        """Apply the edit."""
        if self._hex_view._data:
            if isinstance(self._hex_view._data, bytes):
                self._hex_view._data = bytearray(self._hex_view._data)
            for i, b in enumerate(self._new_bytes):
                if self._offset + i < len(self._hex_view._data):
                    self._hex_view._data[self._offset + i] = b
            self._hex_view.viewport().update()
            # Broadcast as a single range edit — downstream views refresh
            # once for the whole span rather than once per byte.
            self._hex_view.bytes_modified.emit(
                self._hex_view._base_address + self._offset,
                len(self._new_bytes),
            )

    def undo(self):
        """Reverse the edit."""
        if self._hex_view._data:
            if isinstance(self._hex_view._data, bytes):
                self._hex_view._data = bytearray(self._hex_view._data)
            for i, b in enumerate(self._old_bytes):
                if self._offset + i < len(self._hex_view._data):
                    self._hex_view._data[self._offset + i] = b
            self._hex_view.viewport().update()
            self._hex_view.bytes_modified.emit(
                self._hex_view._base_address + self._offset,
                len(self._old_bytes),
            )


class HexViewWidget(QAbstractScrollArea):
    """
    A hex view widget with virtual scrolling.

    Features:
    - Virtual scrolling for large files
    - Address column, hex bytes, ASCII sidebar
    - Selection support
    - Configurable bytes per line
    - Component highlighting
    """

    address_changed = Signal(int)  # Emitted when cursor address changes
    selection_changed = Signal(int, int)  # Emitted when selection changes (start, end)
    byte_modified = Signal(int, int)  # Emitted when a single byte is modified (address, value)
    # Emitted on any edit (single or range) as (start_address, count).
    # Downstream views (disasm, source correlation) subscribe to this
    # instead of byte_modified to catch multi-byte paste/fill edits too.
    bytes_modified = Signal(int, int)
    search_result = Signal(int, int)  # Emitted when search completes (match_index, total_matches)
    search_requested = Signal()  # Emitted when user presses Ctrl+F
    undo_available = Signal(bool)  # Emitted when undo availability changes
    redo_available = Signal(bool)  # Emitted when redo availability changes
    region_classified = Signal(int, int, str, str)  # (start, end, type_name, label)

    # Color scheme
    COLORS = {
        'background': QColor(30, 30, 30),
        'background_alt': QColor(35, 35, 38),  # Alternating row for readability
        'text': QColor(220, 220, 220),
        'address': QColor(100, 180, 100),
        'gutter': QColor(40, 40, 45),
        'hex_even': QColor(200, 200, 200),
        'hex_odd': QColor(180, 180, 220),
        'ascii': QColor(180, 220, 180),
        'ascii_nonprint': QColor(100, 100, 100),
        'selection': QColor(60, 80, 120),
        'cursor': QColor(255, 200, 0),
        'separator': QColor(50, 50, 55),
        'highlight': QColor(80, 60, 40),
        'entry_point': QColor(180, 100, 100),  # Red-ish for entry points
        'vector': QColor(100, 100, 180),  # Blue-ish for interrupt vectors
        'search_match': QColor(120, 100, 50),  # Highlight for search matches
    }

    def __init__(self, parent=None):
        super().__init__(parent)

        # Data
        self._data: Optional[bytes] = None
        self._base_address: int = 0
        self._bytes_per_line: int = 16

        # View state
        self._cursor_pos: int = 0
        self._selection_start: int = -1
        self._selection_end: int = -1
        self._highlight_ranges: list[tuple[int, int, QColor]] = []

        # Annotations for rich tooltips
        self._annotations: Optional["RomAnnotations"] = None

        # Region map for background coloring
        self._region_map: Optional["RegionMap"] = None
        self._region_colors_cache: dict[str, QColor] = {}  # type_name → QColor

        # Search state
        self._search_matches: list[int] = []  # List of match offsets
        self._current_match_index: int = -1
        self._search_pattern: bytes = b""
        self._search_highlight_color = QColor(255, 255, 0, 80)  # Yellow highlight

        # Undo/redo stack
        self._undo_stack = QUndoStack(self)
        self._undo_stack.canUndoChanged.connect(self.undo_available.emit)
        self._undo_stack.canRedoChanged.connect(self.redo_available.emit)

        # Edit mode state
        self._edit_mode = False  # Whether currently in hex edit mode
        self._edit_nibble = 0  # 0 = high nibble, 1 = low nibble

        # Font setup
        self._font = QFont("Consolas", 10)
        if not QFontMetrics(self._font).horizontalAdvance("W"):
            self._font = QFont("Courier New", 10)
        self._font.setStyleHint(QFont.Monospace)
        self.setFont(self._font)

        # Metrics (calculated in _update_metrics)
        self._char_width: int = 0
        self._char_height: int = 0
        self._line_height: int = 0
        self._addr_width: int = 0
        self._hex_width: int = 0
        self._ascii_width: int = 0
        self._total_width: int = 0

        # Setup
        self.setFocusPolicy(Qt.StrongFocus)
        self.setMouseTracking(True)
        self.viewport().setAutoFillBackground(False)

        self._update_metrics()

    def _update_metrics(self):
        """Recalculate dimensions based on font."""
        fm = QFontMetrics(self._font)
        self._char_width = fm.horizontalAdvance('0')
        self._char_height = fm.height()
        self._line_height = self._char_height + 2

        # Column widths
        self._addr_width = self._char_width * 8 + 10  # "FF0000: "
        self._hex_width = self._char_width * (self._bytes_per_line * 3)  # "00 " per byte
        self._ascii_width = self._char_width * self._bytes_per_line + 10
        self._total_width = self._addr_width + self._hex_width + self._ascii_width + 20

        self._update_scrollbars()

    def _update_scrollbars(self):
        """Update scrollbar ranges."""
        if not self._data:
            self.verticalScrollBar().setRange(0, 0)
            return

        total_lines = (len(self._data) + self._bytes_per_line - 1) // self._bytes_per_line
        visible_lines = self.viewport().height() // self._line_height

        self.verticalScrollBar().setRange(0, max(0, total_lines - visible_lines))
        self.verticalScrollBar().setPageStep(visible_lines)

    def set_data(self, data: bytes, base_address: int = 0):
        """Set the data to display."""
        self._data = data
        self._base_address = base_address
        self._cursor_pos = 0
        self._selection_start = -1
        self._selection_end = -1
        self._highlight_ranges.clear()
        self._update_scrollbars()
        self.viewport().update()

    def set_base_address(self, address: int):
        """Set the base address for display."""
        self._base_address = address
        self.viewport().update()

    def goto_address(self, address: int):
        """Scroll to show the given address."""
        if not self._data:
            return

        offset = address - self._base_address
        if 0 <= offset < len(self._data):
            line = offset // self._bytes_per_line
            self.verticalScrollBar().setValue(line)
            self._cursor_pos = offset
            self.viewport().update()
            self.address_changed.emit(address)

    def highlight_range(self, start: int, end: int, color: QColor):
        """Add a highlighted range (absolute addresses)."""
        self._highlight_ranges.append((start, end, color))
        self.viewport().update()

    def clear_highlights(self):
        """Clear all highlight ranges."""
        self._highlight_ranges.clear()
        self.viewport().update()

    def search(self, pattern: str, search_type: str = "hex", case_sensitive: bool = False) -> int:
        """
        Search for a pattern in the data.

        Args:
            pattern: The pattern to search for
            search_type: "hex" for hex bytes (e.g., "4C 00 FF"), "ascii" for text
            case_sensitive: Whether ASCII search is case-sensitive

        Returns:
            Number of matches found
        """
        if not self._data or not pattern:
            self._search_matches.clear()
            self._current_match_index = -1
            self._search_pattern = b""
            return 0

        # Convert pattern to bytes
        if search_type == "hex":
            try:
                # Remove spaces and convert hex string to bytes
                hex_str = pattern.replace(" ", "").replace("0x", "").replace("$", "")
                if len(hex_str) % 2 != 0:
                    hex_str = "0" + hex_str
                self._search_pattern = bytes.fromhex(hex_str)
            except ValueError:
                self._search_matches.clear()
                return 0
        else:
            # ASCII search
            if case_sensitive:
                self._search_pattern = pattern.encode('latin-1', errors='replace')
            else:
                self._search_pattern = pattern.lower().encode('latin-1', errors='replace')

        # Find all matches
        self._search_matches.clear()
        if case_sensitive or search_type == "hex":
            data_to_search = self._data
        else:
            # Convert uppercase letters to lowercase for case-insensitive search
            data_to_search = bytes(
                (b + 32) if 65 <= b <= 90 else b for b in self._data
            )

        # Use simple byte search
        pattern_len = len(self._search_pattern)
        pos = 0
        while True:
            pos = data_to_search.find(self._search_pattern, pos)
            if pos == -1:
                break
            self._search_matches.append(pos)
            pos += 1  # Allow overlapping matches

        # Reset match index
        self._current_match_index = 0 if self._search_matches else -1

        # Navigate to first match if found
        if self._search_matches:
            self.goto_address(self._base_address + self._search_matches[0])

        self.viewport().update()
        self.search_result.emit(
            self._current_match_index + 1 if self._current_match_index >= 0 else 0,
            len(self._search_matches)
        )
        return len(self._search_matches)

    def find_next(self) -> bool:
        """Navigate to the next search match."""
        if not self._search_matches:
            return False

        self._current_match_index = (self._current_match_index + 1) % len(self._search_matches)
        self.goto_address(self._base_address + self._search_matches[self._current_match_index])
        self.viewport().update()
        self.search_result.emit(self._current_match_index + 1, len(self._search_matches))
        return True

    def find_previous(self) -> bool:
        """Navigate to the previous search match."""
        if not self._search_matches:
            return False

        self._current_match_index = (self._current_match_index - 1) % len(self._search_matches)
        self.goto_address(self._base_address + self._search_matches[self._current_match_index])
        self.viewport().update()
        self.search_result.emit(self._current_match_index + 1, len(self._search_matches))
        return True

    def clear_search(self):
        """Clear search results."""
        self._search_matches.clear()
        self._current_match_index = -1
        self._search_pattern = b""
        self.viewport().update()
        self.search_result.emit(0, 0)

    def get_search_match_count(self) -> int:
        """Get the number of search matches."""
        return len(self._search_matches)

    def get_current_match_index(self) -> int:
        """Get the current match index (0-based), or -1 if no matches."""
        return self._current_match_index

    # Undo/Redo methods

    def undo(self):
        """Undo the last edit."""
        self._undo_stack.undo()

    def redo(self):
        """Redo the last undone edit."""
        self._undo_stack.redo()

    def can_undo(self) -> bool:
        """Check if undo is available."""
        return self._undo_stack.canUndo()

    def can_redo(self) -> bool:
        """Check if redo is available."""
        return self._undo_stack.canRedo()

    def clear_undo_stack(self):
        """Clear the undo/redo history."""
        self._undo_stack.clear()

    def get_undo_stack(self) -> QUndoStack:
        """Get the undo stack for external use (e.g., undo view)."""
        return self._undo_stack

    def edit_byte(self, offset: int, new_value: int):
        """Edit a single byte with undo support."""
        if not self._data or offset < 0 or offset >= len(self._data):
            return

        old_value = self._data[offset]
        if old_value != new_value:
            cmd = ByteEditCommand(self, offset, old_value, new_value)
            self._undo_stack.push(cmd)

    def edit_bytes(self, offset: int, new_bytes: bytes):
        """Edit multiple bytes with undo support."""
        if not self._data or offset < 0:
            return

        end_offset = min(offset + len(new_bytes), len(self._data))
        actual_len = end_offset - offset
        if actual_len <= 0:
            return

        old_bytes = bytes(self._data[offset:end_offset])
        new_bytes = new_bytes[:actual_len]

        if old_bytes != new_bytes:
            cmd = MultiByteEditCommand(self, offset, old_bytes, new_bytes)
            self._undo_stack.push(cmd)

    def set_region_map(self, region_map: "RegionMap") -> None:
        """Set region map for background coloring of classified regions."""
        self._region_map = region_map
        # Build colour cache from REGION_COLORS
        self._region_colors_cache.clear()
        try:
            from romiigs.ui.widgets.region_legend import REGION_COLORS
            for rt, color in REGION_COLORS.items():
                c = QColor(color)
                c.setAlpha(30)  # subtle background tint
                self._region_colors_cache[rt.name] = c
        except ImportError:
            pass
        self.viewport().update()

    def set_annotations(self, annotations: "RomAnnotations"):
        """Set annotations for rich tooltip display."""
        self._annotations = annotations

    def _get_tooltip_for_address(self, address: int, byte: int) -> str:
        """Build a rich tooltip for the given address."""
        lines = [f"<b>${address:06X}</b>: ${byte:02X} ({byte})"]

        if self._annotations:
            # Check for entry point
            ep = self._annotations.get_rich_entry_point_at(address)
            if ep:
                lines.append(f"<br><b>Entry Point:</b> {ep.name}")
                if ep.convention:
                    lines.append(f"Convention: {ep.convention}")
                if ep.purpose:
                    lines.append(f"Purpose: {ep.purpose}")
                if ep.inputs:
                    inputs_str = ", ".join(f"{k}={v}" for k, v in ep.inputs.items())
                    lines.append(f"Inputs: {inputs_str}")
                if ep.outputs:
                    outputs_str = ", ".join(f"{k}={v}" for k, v in ep.outputs.items())
                    lines.append(f"Outputs: {outputs_str}")

            # Check for interrupt vector
            vec = self._annotations.get_interrupt_vector_at(address)
            if vec:
                lines.append(f"<br><b>Vector:</b> {vec.name}")
                if vec.source:
                    lines.append(f"Source: {vec.source}")

            # Check for component
            comp = self._annotations.get_component_at(address)
            if comp:
                offset_in_comp = address - comp.address
                lines.append(f"<br><i>{comp.name}</i> +${offset_in_comp:04X}")

            # Check for hardware register (I/O space $C0xx)
            reg = self._annotations.get_hardware_register_at(address)
            if reg:
                lines.append(f"<br><b>Hardware Register:</b> {reg.name}")
                if reg.purpose:
                    lines.append(f"{reg.purpose}")
                lines.append(f"<i>Component: {reg.component}</i>")

            # Check for data structure
            ds_result = self._annotations.get_data_structure_at(address)
            if ds_result:
                ds, offset = ds_result
                lines.append(f"<br><b>Structure:</b> {ds.name}")
                lines.append(f"Offset: +${offset:02X} of {ds.size} bytes")
                # Try to identify the field
                if ds.fields:
                    for field_name, field_desc in ds.fields.items():
                        # Parse field offset from description like "+0: description"
                        if isinstance(field_desc, str) and field_desc.startswith("+"):
                            try:
                                field_offset = int(field_desc.split(":")[0].strip("+").strip())
                                # Check if this offset is at or near the field
                                if offset == field_offset:
                                    lines.append(f"<i>Field: {field_name}</i>")
                                    break
                            except (ValueError, IndexError):
                                pass

            # Check for inline annotation
            ann = self._annotations.get_annotation_at(address)
            if ann:
                if ann.label:
                    lines.append(f"<br><b>{ann.label}</b>")
                if ann.comment:
                    lines.append(f"{ann.comment}")

        return "<br>".join(lines)

    def set_component_highlights(self, components: list):
        """Set highlights for ROM components.

        Args:
            components: List of Component objects with address, size, and color attributes
        """
        self._highlight_ranges.clear()
        for comp in components:
            # Use a darker version of the component color for background
            color = QColor(comp.color)
            color.setAlpha(40)  # Semi-transparent
            self._highlight_ranges.append((comp.address, comp.address + comp.size, color))
        self.viewport().update()

    def _offset_to_address(self, offset: int) -> int:
        """Convert data offset to absolute address."""
        return self._base_address + offset

    def _address_to_offset(self, address: int) -> int:
        """Convert absolute address to data offset."""
        return address - self._base_address

    def _handle_hex_input(self, hex_char: str):
        """Handle hex digit input for byte editing."""
        if not self._data or self._cursor_pos < 0 or self._cursor_pos >= len(self._data):
            return

        nibble_value = int(hex_char, 16)
        current_byte = self._data[self._cursor_pos]

        if self._edit_nibble == 0:
            # Editing high nibble
            new_value = (nibble_value << 4) | (current_byte & 0x0F)
            self.edit_byte(self._cursor_pos, new_value)
            self._edit_nibble = 1
        else:
            # Editing low nibble
            new_value = (current_byte & 0xF0) | nibble_value
            self.edit_byte(self._cursor_pos, new_value)
            # Move to next byte
            self._edit_nibble = 0
            if self._cursor_pos < len(self._data) - 1:
                self._cursor_pos += 1

        self.viewport().update()
        self.address_changed.emit(self._offset_to_address(self._cursor_pos))

    def _pos_to_offset(self, pos: QPoint) -> int:
        """Convert widget position to data offset."""
        if not self._data:
            return -1

        line = self.verticalScrollBar().value() + pos.y() // self._line_height

        # Check if in hex area
        x = pos.x() - self._addr_width
        if 0 <= x < self._hex_width:
            col = x // (self._char_width * 3)
            if 0 <= col < self._bytes_per_line:
                offset = line * self._bytes_per_line + col
                if 0 <= offset < len(self._data):
                    return offset

        # Check if in ASCII area
        x = pos.x() - self._addr_width - self._hex_width - 10
        if 0 <= x < self._ascii_width:
            col = x // self._char_width
            if 0 <= col < self._bytes_per_line:
                offset = line * self._bytes_per_line + col
                if 0 <= offset < len(self._data):
                    return offset

        return -1

    def paintEvent(self, event: QPaintEvent):
        """Paint the hex view."""
        if not self._data:
            return

        painter = QPainter(self.viewport())
        painter.setFont(self._font)

        # Background
        painter.fillRect(event.rect(), self.COLORS['background'])

        # Calculate visible range
        first_line = self.verticalScrollBar().value()
        visible_lines = self.viewport().height() // self._line_height + 1

        # Calculate gutter width
        gutter_width = self._char_width

        y = 0
        for line_idx in range(first_line, min(first_line + visible_lines,
                             (len(self._data) + self._bytes_per_line - 1) // self._bytes_per_line)):

            line_offset = line_idx * self._bytes_per_line
            line_addr = self._base_address + line_offset
            viewport_width = self.viewport().width()

            # Alternating row background
            if line_idx % 2 == 1:
                painter.fillRect(QRect(gutter_width, y, viewport_width - gutter_width, self._line_height),
                               self.COLORS['background_alt'])

            # Gutter (left margin)
            painter.fillRect(QRect(0, y, gutter_width, self._line_height), self.COLORS['gutter'])

            # Draw search match highlights for this line
            if self._search_matches and self._search_pattern:
                pattern_len = len(self._search_pattern)
                for match_idx, match_offset in enumerate(self._search_matches):
                    match_end = match_offset + pattern_len
                    if match_offset < line_offset + self._bytes_per_line and match_end > line_offset:
                        # This match overlaps this line
                        start_col = max(0, match_offset - line_offset)
                        end_col = min(self._bytes_per_line, match_end - line_offset)

                        # Use brighter color for current match
                        if match_idx == self._current_match_index:
                            match_color = QColor(255, 200, 0, 120)  # Bright orange for current
                        else:
                            match_color = self._search_highlight_color

                        # Highlight hex area
                        hx = self._addr_width + start_col * self._char_width * 3
                        hw = (end_col - start_col) * self._char_width * 3
                        painter.fillRect(QRect(hx, y, hw, self._line_height), match_color)

                        # Highlight ASCII area
                        ax = self._addr_width + self._hex_width + 10 + start_col * self._char_width
                        aw = (end_col - start_col) * self._char_width
                        painter.fillRect(QRect(ax, y, aw, self._line_height), match_color)

            # Draw region-type background colors for this line
            if self._region_map and self._region_colors_cache:
                col = 0
                while col < self._bytes_per_line:
                    off = line_offset + col
                    if off >= len(self._data):
                        break
                    addr = self._base_address + off
                    r = self._region_map.get_region_at(addr)
                    if r is None:
                        col += 1
                        continue
                    color = self._region_colors_cache.get(r.region_type.name)
                    if color is None:
                        col += 1
                        continue
                    # Extend to the end of this region within the line
                    region_end_off = min(self._address_to_offset(r.end),
                                         len(self._data))
                    end_col = min(self._bytes_per_line,
                                  region_end_off - line_offset)
                    if end_col <= col:
                        col += 1
                        continue
                    # Hex area background
                    hx = self._addr_width + col * self._char_width * 3
                    hw = (end_col - col) * self._char_width * 3
                    painter.fillRect(QRect(hx, y, hw, self._line_height), color)
                    # ASCII area background
                    ax = (self._addr_width + self._hex_width + 10
                          + col * self._char_width)
                    aw = (end_col - col) * self._char_width
                    painter.fillRect(QRect(ax, y, aw, self._line_height), color)
                    col = end_col

            # Draw component highlights for this line
            for hl_start, hl_end, hl_color in self._highlight_ranges:
                hl_start_off = self._address_to_offset(hl_start)
                hl_end_off = self._address_to_offset(hl_end)

                if hl_start_off <= line_offset + self._bytes_per_line and hl_end_off >= line_offset:
                    # This line overlaps the highlight
                    start_col = max(0, hl_start_off - line_offset)
                    end_col = min(self._bytes_per_line, hl_end_off - line_offset)

                    # Highlight hex area
                    hx = self._addr_width + start_col * self._char_width * 3
                    hw = (end_col - start_col) * self._char_width * 3
                    painter.fillRect(QRect(hx, y, hw, self._line_height), hl_color)

                    # Highlight ASCII area
                    ax = self._addr_width + self._hex_width + 10 + start_col * self._char_width
                    aw = (end_col - start_col) * self._char_width
                    painter.fillRect(QRect(ax, y, aw, self._line_height), hl_color)

            # Draw selection
            if self._selection_start >= 0 and self._selection_end >= 0:
                sel_start = min(self._selection_start, self._selection_end)
                sel_end = max(self._selection_start, self._selection_end)

                if sel_start <= line_offset + self._bytes_per_line and sel_end >= line_offset:
                    start_col = max(0, sel_start - line_offset)
                    end_col = min(self._bytes_per_line, sel_end - line_offset + 1)

                    # Selection highlight
                    hx = self._addr_width + start_col * self._char_width * 3
                    hw = (end_col - start_col) * self._char_width * 3
                    painter.fillRect(QRect(hx, y, hw, self._line_height), self.COLORS['selection'])

            # Address column - check for entry points on this line
            has_entry_point = False
            entry_point_name = ""
            if self._annotations:
                for i in range(self._bytes_per_line):
                    check_addr = line_addr + i
                    ep = self._annotations.get_rich_entry_point_at(check_addr)
                    if ep:
                        has_entry_point = True
                        entry_point_name = ep.name
                        break
                    vec = self._annotations.get_interrupt_vector_at(check_addr)
                    if vec:
                        has_entry_point = True
                        entry_point_name = vec.name
                        break

            if has_entry_point:
                # Draw entry point marker
                painter.setPen(self.COLORS['entry_point'])
                painter.drawText(5, y + self._char_height, f"${line_addr:06X}:")
                # Draw marker triangle
                painter.setBrush(QBrush(self.COLORS['entry_point']))
                triangle = QPolygon([
                    QPoint(2, y + 4),
                    QPoint(2, y + self._char_height - 2),
                    QPoint(6, y + self._char_height // 2 + 1)
                ])
                painter.drawPolygon(triangle)
            else:
                painter.setPen(self.COLORS['address'])
                painter.drawText(5, y + self._char_height, f"${line_addr:06X}:")

            # Hex bytes
            x = self._addr_width
            for i in range(self._bytes_per_line):
                offset = line_offset + i
                if offset >= len(self._data):
                    break

                byte = self._data[offset]

                # Alternate colors for readability
                if i % 2 == 0:
                    painter.setPen(self.COLORS['hex_even'])
                else:
                    painter.setPen(self.COLORS['hex_odd'])

                # Cursor highlight
                if offset == self._cursor_pos:
                    painter.fillRect(QRect(x, y, self._char_width * 2, self._line_height),
                                   self.COLORS['cursor'])
                    painter.setPen(QColor(0, 0, 0))

                painter.drawText(x, y + self._char_height, f"{byte:02X}")
                x += self._char_width * 3

            # Separator
            sep_x = self._addr_width + self._hex_width + 5
            painter.setPen(self.COLORS['separator'])
            painter.drawLine(sep_x, y, sep_x, y + self._line_height)

            # ASCII column
            x = self._addr_width + self._hex_width + 10
            for i in range(self._bytes_per_line):
                offset = line_offset + i
                if offset >= len(self._data):
                    break

                byte = self._data[offset]

                if 32 <= byte < 127:
                    painter.setPen(self.COLORS['ascii'])
                    char = chr(byte)
                else:
                    painter.setPen(self.COLORS['ascii_nonprint'])
                    char = '.'

                painter.drawText(x, y + self._char_height, char)
                x += self._char_width

            y += self._line_height

    def resizeEvent(self, event: QResizeEvent):
        """Handle resize."""
        super().resizeEvent(event)
        self._update_scrollbars()

    def mousePressEvent(self, event: QMouseEvent):
        """Handle mouse press for selection."""
        if event.button() == Qt.LeftButton:
            offset = self._pos_to_offset(event.pos())
            if offset >= 0:
                self._cursor_pos = offset
                self._selection_start = offset
                self._selection_end = offset
                self.viewport().update()
                self.address_changed.emit(self._offset_to_address(offset))

    def mouseMoveEvent(self, event: QMouseEvent):
        """Handle mouse move for selection dragging."""
        if event.buttons() & Qt.LeftButton:
            offset = self._pos_to_offset(event.pos())
            if offset >= 0:
                self._selection_end = offset
                self._cursor_pos = offset
                self.viewport().update()
                self.selection_changed.emit(
                    min(self._selection_start, self._selection_end),
                    max(self._selection_start, self._selection_end)
                )
        else:
            # Show tooltip with address info and annotations
            offset = self._pos_to_offset(event.pos())
            if offset >= 0:
                addr = self._offset_to_address(offset)
                byte = self._data[offset]
                tooltip = self._get_tooltip_for_address(addr, byte)
                QToolTip.showText(event.globalPos(), tooltip)

    def contextMenuEvent(self, event):
        """Show context menu for region classification."""
        if not self._data:
            return

        offset = self._pos_to_offset(event.pos())
        if offset < 0:
            return

        # Determine address range from selection or cursor
        if self._selection_start >= 0 and self._selection_end >= 0:
            sel_start = min(self._selection_start, self._selection_end)
            sel_end = max(self._selection_start, self._selection_end) + 1
            start_addr = self._offset_to_address(sel_start)
            end_addr = self._offset_to_address(sel_end)
        else:
            start_addr = self._offset_to_address(offset)
            end_addr = start_addr + 1

        # Let the application-wide QMenu stylesheet (from ThemeManager)
        # handle background/foreground colors so Ctrl+T tracks the menu too.
        menu = QMenu(self)

        header = menu.addAction(
            f"${start_addr:06X}-${end_addr:06X} ({end_addr - start_addr} bytes)")
        header.setEnabled(False)
        menu.addSeparator()

        mark_menu = menu.addMenu("Mark Selection As...")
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
            ("Pointer Table", "POINTER_TABLE"),
            ("Structure", "STRUCTURE"),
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

    def _set_region_label(self, start_addr: int, end_addr: int):
        """Prompt user for a region label and emit classification."""
        label, ok = QInputDialog.getText(
            self, "Set Region Label",
            f"Label for ${start_addr:06X}-${end_addr:06X}:")
        if ok and label:
            self.region_classified.emit(start_addr, end_addr, "LABEL", label)

    def wheelEvent(self, event: QWheelEvent):
        """Handle mouse wheel scrolling."""
        delta = event.angleDelta().y()
        if delta > 0:
            self.verticalScrollBar().setValue(
                self.verticalScrollBar().value() - 3
            )
        else:
            self.verticalScrollBar().setValue(
                self.verticalScrollBar().value() + 3
            )
        event.accept()

    def keyPressEvent(self, event: QKeyEvent):
        """Handle keyboard navigation and editing."""
        if not self._data:
            return

        key = event.key()
        modifiers = event.modifiers()

        # Undo/Redo and other shortcuts
        if modifiers & Qt.ControlModifier:
            if key == Qt.Key_Z:
                if modifiers & Qt.ShiftModifier:
                    self.redo()
                else:
                    self.undo()
                return
            elif key == Qt.Key_Y:
                self.redo()
                return
            elif key == Qt.Key_F:
                self.search_requested.emit()
                return

        # Hex digit input for editing
        hex_char = event.text().upper()
        if len(hex_char) == 1 and hex_char in "0123456789ABCDEF":
            self._handle_hex_input(hex_char)
            return

        # Navigation keys
        if key == Qt.Key_Up:
            self._cursor_pos = max(0, self._cursor_pos - self._bytes_per_line)
            self._edit_nibble = 0
        elif key == Qt.Key_Down:
            self._cursor_pos = min(len(self._data) - 1,
                                  self._cursor_pos + self._bytes_per_line)
            self._edit_nibble = 0
        elif key == Qt.Key_Left:
            if self._edit_nibble == 1:
                self._edit_nibble = 0
            else:
                self._cursor_pos = max(0, self._cursor_pos - 1)
                self._edit_nibble = 0
        elif key == Qt.Key_Right:
            if self._edit_nibble == 0:
                self._edit_nibble = 1
            else:
                self._cursor_pos = min(len(self._data) - 1, self._cursor_pos + 1)
                self._edit_nibble = 0
        elif key == Qt.Key_PageUp:
            lines = self.viewport().height() // self._line_height
            self._cursor_pos = max(0, self._cursor_pos - lines * self._bytes_per_line)
            self._edit_nibble = 0
        elif key == Qt.Key_PageDown:
            lines = self.viewport().height() // self._line_height
            self._cursor_pos = min(len(self._data) - 1,
                                  self._cursor_pos + lines * self._bytes_per_line)
            self._edit_nibble = 0
        elif key == Qt.Key_Home:
            if modifiers & Qt.ControlModifier:
                self._cursor_pos = 0
            else:
                self._cursor_pos = (self._cursor_pos // self._bytes_per_line) * self._bytes_per_line
            self._edit_nibble = 0
        elif key == Qt.Key_End:
            if modifiers & Qt.ControlModifier:
                self._cursor_pos = len(self._data) - 1
            else:
                line_start = (self._cursor_pos // self._bytes_per_line) * self._bytes_per_line
                self._cursor_pos = min(len(self._data) - 1,
                                      line_start + self._bytes_per_line - 1)
            self._edit_nibble = 0
        else:
            super().keyPressEvent(event)
            return

        # Update selection if shift is held
        if event.modifiers() & Qt.ShiftModifier:
            if self._selection_start < 0:
                self._selection_start = self._cursor_pos
            self._selection_end = self._cursor_pos
        else:
            self._selection_start = -1
            self._selection_end = -1

        # Ensure cursor is visible
        cursor_line = self._cursor_pos // self._bytes_per_line
        visible_start = self.verticalScrollBar().value()
        visible_lines = self.viewport().height() // self._line_height

        if cursor_line < visible_start:
            self.verticalScrollBar().setValue(cursor_line)
        elif cursor_line >= visible_start + visible_lines:
            self.verticalScrollBar().setValue(cursor_line - visible_lines + 1)

        self.viewport().update()
        self.address_changed.emit(self._offset_to_address(self._cursor_pos))

    def sizeHint(self) -> QSize:
        """Return preferred size."""
        return QSize(self._total_width, 400)

    def minimumSizeHint(self) -> QSize:
        """Return minimum size."""
        return QSize(400, 200)


class HexSearchBar(QWidget):
    """Search bar widget for hex view."""

    def __init__(self, hex_view: HexViewWidget, parent=None):
        super().__init__(parent)
        self._hex_view = hex_view

        # Layout
        layout = QHBoxLayout(self)
        layout.setContentsMargins(5, 2, 5, 2)
        layout.setSpacing(5)

        # Search input
        self._search_input = QLineEdit()
        self._search_input.setPlaceholderText("Search (hex: '4C 00', ascii: 'text')")
        self._search_input.returnPressed.connect(self._on_search)
        layout.addWidget(self._search_input, stretch=1)

        # Search type selector
        self._search_type = QComboBox()
        self._search_type.addItems(["Hex", "ASCII"])
        self._search_type.setFixedWidth(70)
        layout.addWidget(self._search_type)

        # Case sensitive checkbox (only for ASCII)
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

        # Connect to hex view search result signal
        self._hex_view.search_result.connect(self._on_search_result)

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
        search_type = "hex" if self._search_type.currentText() == "Hex" else "ascii"
        case_sensitive = self._case_sensitive.isChecked()
        self._hex_view.search(pattern, search_type, case_sensitive)

    def _on_next(self):
        """Go to next match."""
        if not self._hex_view.find_next():
            # No matches, trigger new search
            self._on_search()

    def _on_prev(self):
        """Go to previous match."""
        self._hex_view.find_previous()

    def _on_close(self):
        """Close search bar."""
        self._hex_view.clear_search()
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
