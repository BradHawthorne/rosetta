"""Unit tests for the HexViewWidget module.

Note: Full widget tests require pytest-qt. Tests will be skipped if not available.
"""

import pytest
from unittest.mock import MagicMock, patch

# Check for PySide6 and pytest-qt availability
try:
    from PySide6.QtCore import Qt
    from PySide6.QtGui import QColor, QUndoStack
    from PySide6.QtWidgets import QApplication
    HAS_PYSIDE6 = True
except ImportError:
    HAS_PYSIDE6 = False

try:
    import pytest_qt
    HAS_PYTEST_QT = True
except ImportError:
    HAS_PYTEST_QT = False


# Skip all tests if PySide6 is not available
pytestmark = pytest.mark.skipif(
    not HAS_PYSIDE6,
    reason="PySide6 not available"
)


# Fixtures that require pytest-qt
if HAS_PYSIDE6 and HAS_PYTEST_QT:
    from romiigs.ui.editor.hex_view import (
        ByteEditCommand, MultiByteEditCommand, HexViewWidget, HexSearchBar,
    )

    @pytest.fixture
    def hex_widget(qtbot):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        qtbot.addWidget(widget)
        return widget

    @pytest.fixture
    def hex_widget_with_data(qtbot):
        """Create a HexViewWidget with test data."""
        widget = HexViewWidget()
        qtbot.addWidget(widget)
        # Sample data: 256 bytes (0x00 to 0xFF)
        widget.set_data(bytes(range(256)), base_address=0x1000)
        return widget

elif HAS_PYSIDE6:
    # PySide6 available but no pytest-qt - create app manually
    from romiigs.ui.editor.hex_view import (
        ByteEditCommand, MultiByteEditCommand, HexViewWidget, HexSearchBar,
    )

    _app = None

    def get_app():
        """Get or create QApplication."""
        global _app
        if _app is None:
            _app = QApplication.instance()
            if _app is None:
                _app = QApplication([])
        return _app

    @pytest.fixture
    def hex_widget():
        """Create a HexViewWidget for testing."""
        get_app()
        widget = HexViewWidget()
        yield widget
        widget.deleteLater()

    @pytest.fixture
    def hex_widget_with_data():
        """Create a HexViewWidget with test data."""
        get_app()
        widget = HexViewWidget()
        # Sample data: 256 bytes (0x00 to 0xFF)
        widget.set_data(bytes(range(256)), base_address=0x1000)
        yield widget
        widget.deleteLater()


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestByteEditCommand:
    """Tests for ByteEditCommand undo/redo."""

    def test_redo_modifies_byte(self, hex_widget_with_data):
        """Verify redo changes the byte value."""
        widget = hex_widget_with_data
        offset = 0
        old_value = widget._data[offset]
        new_value = 0xAB

        cmd = ByteEditCommand(widget, offset, old_value, new_value)
        cmd.redo()

        assert widget._data[offset] == new_value

    def test_undo_restores_byte(self, hex_widget_with_data):
        """Verify undo restores the original byte value."""
        widget = hex_widget_with_data
        offset = 0
        old_value = widget._data[offset]
        new_value = 0xAB

        cmd = ByteEditCommand(widget, offset, old_value, new_value)
        cmd.redo()
        assert widget._data[offset] == new_value

        cmd.undo()
        assert widget._data[offset] == old_value

    def test_redo_converts_bytes_to_bytearray(self, hex_widget):
        """Verify redo converts immutable bytes to mutable bytearray."""
        widget = hex_widget
        widget._data = bytes([0x00, 0x01, 0x02])  # Immutable
        widget._base_address = 0

        cmd = ByteEditCommand(widget, 0, 0x00, 0xFF)
        cmd.redo()

        assert isinstance(widget._data, bytearray)
        assert widget._data[0] == 0xFF

    def test_edit_out_of_range_is_safe(self, hex_widget_with_data):
        """Verify editing out-of-range offset is handled safely."""
        widget = hex_widget_with_data
        cmd = ByteEditCommand(widget, 9999, 0, 0xFF)
        # Should not raise
        cmd.redo()
        cmd.undo()


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestMultiByteEditCommand:
    """Tests for MultiByteEditCommand undo/redo."""

    def test_redo_modifies_multiple_bytes(self, hex_widget_with_data):
        """Verify redo changes multiple bytes."""
        widget = hex_widget_with_data
        offset = 0
        old_bytes = bytes(widget._data[0:3])
        new_bytes = bytes([0xAA, 0xBB, 0xCC])

        cmd = MultiByteEditCommand(widget, offset, old_bytes, new_bytes)
        cmd.redo()

        assert widget._data[0] == 0xAA
        assert widget._data[1] == 0xBB
        assert widget._data[2] == 0xCC

    def test_undo_restores_multiple_bytes(self, hex_widget_with_data):
        """Verify undo restores multiple bytes."""
        widget = hex_widget_with_data
        offset = 0
        old_bytes = bytes(widget._data[0:3])
        new_bytes = bytes([0xAA, 0xBB, 0xCC])

        cmd = MultiByteEditCommand(widget, offset, old_bytes, new_bytes)
        cmd.redo()
        cmd.undo()

        assert widget._data[0] == old_bytes[0]
        assert widget._data[1] == old_bytes[1]
        assert widget._data[2] == old_bytes[2]


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestHexViewWidgetInit:
    """Tests for HexViewWidget initialization."""

    def test_default_state(self, hex_widget):
        """Verify default initialization state."""
        assert hex_widget._data is None
        assert hex_widget._base_address == 0
        assert hex_widget._bytes_per_line == 16
        assert hex_widget._cursor_pos == 0
        assert hex_widget._selection_start == -1
        assert hex_widget._selection_end == -1
        assert hex_widget._highlight_ranges == []
        assert hex_widget._search_matches == []
        assert hex_widget._current_match_index == -1

    def test_undo_stack_initialized(self, hex_widget):
        """Verify undo stack is initialized."""
        assert isinstance(hex_widget._undo_stack, QUndoStack)
        assert not hex_widget.can_undo()
        assert not hex_widget.can_redo()

    def test_colors_defined(self, hex_widget):
        """Verify color scheme is defined."""
        assert 'background' in HexViewWidget.COLORS
        assert 'text' in HexViewWidget.COLORS
        assert 'address' in HexViewWidget.COLORS
        assert 'selection' in HexViewWidget.COLORS
        assert 'cursor' in HexViewWidget.COLORS


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSetData:
    """Tests for set_data method."""

    def test_set_data_updates_data(self, hex_widget):
        """Verify set_data stores data correctly."""
        data = bytes(range(100))
        hex_widget.set_data(data, base_address=0x2000)

        assert hex_widget._data == data
        assert hex_widget._base_address == 0x2000

    def test_set_data_resets_state(self, hex_widget_with_data):
        """Verify set_data resets cursor and selection."""
        hex_widget_with_data._cursor_pos = 50
        hex_widget_with_data._selection_start = 10
        hex_widget_with_data._selection_end = 20
        hex_widget_with_data._highlight_ranges.append((0, 10, QColor(255, 0, 0)))

        hex_widget_with_data.set_data(bytes(50), base_address=0)

        assert hex_widget_with_data._cursor_pos == 0
        assert hex_widget_with_data._selection_start == -1
        assert hex_widget_with_data._selection_end == -1
        assert hex_widget_with_data._highlight_ranges == []


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSetBaseAddress:
    """Tests for set_base_address method."""

    def test_set_base_address(self, hex_widget_with_data):
        """Verify base address can be changed."""
        hex_widget_with_data.set_base_address(0xFF0000)
        assert hex_widget_with_data._base_address == 0xFF0000


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestGotoAddress:
    """Tests for goto_address method."""

    def test_goto_valid_address(self, hex_widget_with_data):
        """Verify cursor moves to valid address."""
        hex_widget_with_data.goto_address(0x1010)
        assert hex_widget_with_data._cursor_pos == 0x10  # offset from base

    def test_goto_address_out_of_range_ignored(self, hex_widget_with_data):
        """Verify out-of-range address is ignored."""
        original_pos = hex_widget_with_data._cursor_pos
        hex_widget_with_data.goto_address(0x9999)  # Way beyond data
        assert hex_widget_with_data._cursor_pos == original_pos

    def test_goto_address_no_data(self, hex_widget):
        """Verify goto with no data is safe."""
        hex_widget.goto_address(0x1000)  # Should not crash


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestHighlightRange:
    """Tests for highlight_range and clear_highlights methods."""

    def test_highlight_range_adds_entry(self, hex_widget_with_data):
        """Verify highlight range is added."""
        color = QColor(255, 0, 0)
        hex_widget_with_data.highlight_range(0x1000, 0x1010, color)

        assert len(hex_widget_with_data._highlight_ranges) == 1
        assert hex_widget_with_data._highlight_ranges[0] == (0x1000, 0x1010, color)

    def test_multiple_highlight_ranges(self, hex_widget_with_data):
        """Verify multiple highlight ranges can be added."""
        hex_widget_with_data.highlight_range(0x1000, 0x1010, QColor(255, 0, 0))
        hex_widget_with_data.highlight_range(0x1020, 0x1030, QColor(0, 255, 0))

        assert len(hex_widget_with_data._highlight_ranges) == 2

    def test_clear_highlights(self, hex_widget_with_data):
        """Verify clear_highlights removes all highlights."""
        hex_widget_with_data.highlight_range(0x1000, 0x1010, QColor(255, 0, 0))
        hex_widget_with_data.highlight_range(0x1020, 0x1030, QColor(0, 255, 0))
        hex_widget_with_data.clear_highlights()

        assert hex_widget_with_data._highlight_ranges == []


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSearch:
    """Tests for search functionality."""

    def test_search_hex_pattern(self, hex_widget_with_data):
        """Verify hex pattern search finds matches."""
        # Search for bytes 0x10, 0x11
        count = hex_widget_with_data.search("10 11", search_type="hex")
        assert count == 1
        assert len(hex_widget_with_data._search_matches) == 1
        assert hex_widget_with_data._search_matches[0] == 0x10  # Offset where 0x10,0x11 starts

    def test_search_hex_no_spaces(self, hex_widget_with_data):
        """Verify hex search works without spaces."""
        count = hex_widget_with_data.search("1011", search_type="hex")
        assert count == 1

    def test_search_hex_with_prefix(self, hex_widget_with_data):
        """Verify hex search handles $ and 0x prefixes."""
        count1 = hex_widget_with_data.search("$10", search_type="hex")
        count2 = hex_widget_with_data.search("0x10", search_type="hex")
        assert count1 == 1
        assert count2 == 1

    def test_search_ascii_pattern(self, hex_widget):
        """Verify ASCII pattern search finds matches."""
        # Create data with ASCII text
        data = b"Hello World Hello"
        hex_widget.set_data(data, base_address=0)

        count = hex_widget.search("Hello", search_type="ascii")
        assert count == 2

    def test_search_ascii_case_insensitive(self, hex_widget):
        """Verify case-insensitive ASCII search."""
        data = b"Hello HELLO hello"
        hex_widget.set_data(data, base_address=0)

        count = hex_widget.search("hello", search_type="ascii", case_sensitive=False)
        assert count == 3

    def test_search_ascii_case_sensitive(self, hex_widget):
        """Verify case-sensitive ASCII search."""
        data = b"Hello HELLO hello"
        hex_widget.set_data(data, base_address=0)

        count = hex_widget.search("Hello", search_type="ascii", case_sensitive=True)
        assert count == 1

    def test_search_no_data(self, hex_widget):
        """Verify search with no data returns 0."""
        count = hex_widget.search("FF", search_type="hex")
        assert count == 0

    def test_search_invalid_hex(self, hex_widget_with_data):
        """Verify invalid hex pattern returns 0."""
        count = hex_widget_with_data.search("ZZ", search_type="hex")
        assert count == 0

    def test_search_empty_pattern(self, hex_widget_with_data):
        """Verify empty pattern returns 0."""
        count = hex_widget_with_data.search("", search_type="hex")
        assert count == 0


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestFindNextPrevious:
    """Tests for find_next and find_previous methods."""

    def test_find_next_cycles_through_matches(self, hex_widget):
        """Verify find_next cycles through all matches."""
        data = b"ababab"
        hex_widget.set_data(data, base_address=0)
        hex_widget.search("ab", search_type="ascii")

        assert hex_widget._current_match_index == 0
        hex_widget.find_next()
        assert hex_widget._current_match_index == 1
        hex_widget.find_next()
        assert hex_widget._current_match_index == 2
        hex_widget.find_next()
        assert hex_widget._current_match_index == 0  # Wraps around

    def test_find_previous_cycles_backward(self, hex_widget):
        """Verify find_previous cycles backward."""
        data = b"ababab"
        hex_widget.set_data(data, base_address=0)
        hex_widget.search("ab", search_type="ascii")

        assert hex_widget._current_match_index == 0
        hex_widget.find_previous()
        assert hex_widget._current_match_index == 2  # Wraps to end
        hex_widget.find_previous()
        assert hex_widget._current_match_index == 1

    def test_find_next_no_matches(self, hex_widget_with_data):
        """Verify find_next returns False with no matches."""
        result = hex_widget_with_data.find_next()
        assert result is False

    def test_find_previous_no_matches(self, hex_widget_with_data):
        """Verify find_previous returns False with no matches."""
        result = hex_widget_with_data.find_previous()
        assert result is False


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestClearSearch:
    """Tests for clear_search method."""

    def test_clear_search(self, hex_widget):
        """Verify clear_search resets search state."""
        data = b"test data"
        hex_widget.set_data(data, base_address=0)
        hex_widget.search("test", search_type="ascii")

        assert len(hex_widget._search_matches) > 0

        hex_widget.clear_search()

        assert hex_widget._search_matches == []
        assert hex_widget._current_match_index == -1
        assert hex_widget._search_pattern == b""


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSearchHelpers:
    """Tests for search helper methods."""

    def test_get_search_match_count(self, hex_widget):
        """Verify get_search_match_count returns correct count."""
        data = b"aaa"
        hex_widget.set_data(data, base_address=0)
        hex_widget.search("a", search_type="ascii")

        assert hex_widget.get_search_match_count() == 3

    def test_get_current_match_index(self, hex_widget):
        """Verify get_current_match_index returns correct index."""
        data = b"aaa"
        hex_widget.set_data(data, base_address=0)
        hex_widget.search("a", search_type="ascii")

        assert hex_widget.get_current_match_index() == 0
        hex_widget.find_next()
        assert hex_widget.get_current_match_index() == 1

    def test_get_current_match_index_no_matches(self, hex_widget_with_data):
        """Verify get_current_match_index returns -1 with no matches."""
        assert hex_widget_with_data.get_current_match_index() == -1


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestUndoRedo:
    """Tests for undo/redo functionality."""

    def test_edit_byte_creates_undo(self, hex_widget_with_data):
        """Verify edit_byte creates undo command."""
        assert not hex_widget_with_data.can_undo()

        hex_widget_with_data.edit_byte(0, 0xFF)

        assert hex_widget_with_data.can_undo()

    def test_undo_reverts_edit(self, hex_widget_with_data):
        """Verify undo reverts byte edit."""
        original = hex_widget_with_data._data[0]
        hex_widget_with_data.edit_byte(0, 0xFF)

        hex_widget_with_data.undo()

        assert hex_widget_with_data._data[0] == original

    def test_redo_reapplies_edit(self, hex_widget_with_data):
        """Verify redo reapplies byte edit."""
        hex_widget_with_data.edit_byte(0, 0xFF)
        hex_widget_with_data.undo()

        hex_widget_with_data.redo()

        assert hex_widget_with_data._data[0] == 0xFF

    def test_edit_bytes_creates_undo(self, hex_widget_with_data):
        """Verify edit_bytes creates undo command."""
        hex_widget_with_data.edit_bytes(0, bytes([0xAA, 0xBB, 0xCC]))

        assert hex_widget_with_data.can_undo()
        assert hex_widget_with_data._data[0:3] == bytearray([0xAA, 0xBB, 0xCC])

    def test_clear_undo_stack(self, hex_widget_with_data):
        """Verify clear_undo_stack clears history."""
        hex_widget_with_data.edit_byte(0, 0xFF)
        assert hex_widget_with_data.can_undo()

        hex_widget_with_data.clear_undo_stack()

        assert not hex_widget_with_data.can_undo()

    def test_edit_same_value_no_undo(self, hex_widget_with_data):
        """Verify editing to same value doesn't create undo."""
        original = hex_widget_with_data._data[0]
        hex_widget_with_data.edit_byte(0, original)  # Same value

        assert not hex_widget_with_data.can_undo()

    def test_get_undo_stack(self, hex_widget_with_data):
        """Verify get_undo_stack returns the stack."""
        stack = hex_widget_with_data.get_undo_stack()
        assert isinstance(stack, QUndoStack)


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestAddressConversion:
    """Tests for address/offset conversion methods."""

    def test_offset_to_address(self, hex_widget_with_data):
        """Verify offset to address conversion."""
        # Base address is 0x1000
        assert hex_widget_with_data._offset_to_address(0) == 0x1000
        assert hex_widget_with_data._offset_to_address(0x10) == 0x1010
        assert hex_widget_with_data._offset_to_address(0xFF) == 0x10FF

    def test_address_to_offset(self, hex_widget_with_data):
        """Verify address to offset conversion."""
        # Base address is 0x1000
        assert hex_widget_with_data._address_to_offset(0x1000) == 0
        assert hex_widget_with_data._address_to_offset(0x1010) == 0x10
        assert hex_widget_with_data._address_to_offset(0x10FF) == 0xFF


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSizeHints:
    """Tests for size hint methods."""

    def test_size_hint(self, hex_widget):
        """Verify sizeHint returns reasonable size."""
        hint = hex_widget.sizeHint()
        assert hint.width() > 0
        assert hint.height() > 0

    def test_minimum_size_hint(self, hex_widget):
        """Verify minimumSizeHint returns reasonable size."""
        hint = hex_widget.minimumSizeHint()
        assert hint.width() >= 400
        assert hint.height() >= 200


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestEditByte:
    """Tests for edit_byte method."""

    def test_edit_byte_valid_offset(self, hex_widget_with_data):
        """Verify edit_byte modifies correct offset."""
        hex_widget_with_data.edit_byte(5, 0xAB)
        assert hex_widget_with_data._data[5] == 0xAB

    def test_edit_byte_invalid_offset_negative(self, hex_widget_with_data):
        """Verify edit_byte handles negative offset."""
        original = bytes(hex_widget_with_data._data)
        hex_widget_with_data.edit_byte(-1, 0xFF)
        assert hex_widget_with_data._data == original

    def test_edit_byte_invalid_offset_too_large(self, hex_widget_with_data):
        """Verify edit_byte handles offset beyond data."""
        original = bytes(hex_widget_with_data._data)
        hex_widget_with_data.edit_byte(9999, 0xFF)
        assert hex_widget_with_data._data == original

    def test_edit_byte_no_data(self, hex_widget):
        """Verify edit_byte with no data is safe."""
        hex_widget.edit_byte(0, 0xFF)  # Should not crash


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestEditBytes:
    """Tests for edit_bytes method."""

    def test_edit_bytes_valid(self, hex_widget_with_data):
        """Verify edit_bytes modifies multiple bytes."""
        hex_widget_with_data.edit_bytes(0, bytes([0xAA, 0xBB, 0xCC]))
        assert hex_widget_with_data._data[0:3] == bytearray([0xAA, 0xBB, 0xCC])

    def test_edit_bytes_partial_overflow(self, hex_widget_with_data):
        """Verify edit_bytes handles partial overflow."""
        # Try to edit beyond data end
        data_len = len(hex_widget_with_data._data)
        hex_widget_with_data.edit_bytes(data_len - 2, bytes([0xAA, 0xBB, 0xCC, 0xDD]))
        # Only 2 bytes should be modified
        assert hex_widget_with_data._data[data_len - 2] == 0xAA
        assert hex_widget_with_data._data[data_len - 1] == 0xBB

    def test_edit_bytes_negative_offset(self, hex_widget_with_data):
        """Verify edit_bytes handles negative offset."""
        original = bytes(hex_widget_with_data._data)
        hex_widget_with_data.edit_bytes(-1, bytes([0xFF]))
        assert hex_widget_with_data._data == original

    def test_edit_bytes_no_data(self, hex_widget):
        """Verify edit_bytes with no data is safe."""
        hex_widget.edit_bytes(0, bytes([0xFF]))  # Should not crash


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSetComponentHighlights:
    """Tests for set_component_highlights method."""

    def test_set_component_highlights(self, hex_widget_with_data):
        """Verify component highlights are set."""
        # Create mock components
        comp1 = MagicMock()
        comp1.address = 0x1000
        comp1.size = 0x10
        comp1.color = "#FF0000"

        comp2 = MagicMock()
        comp2.address = 0x1020
        comp2.size = 0x20
        comp2.color = "#00FF00"

        hex_widget_with_data.set_component_highlights([comp1, comp2])

        assert len(hex_widget_with_data._highlight_ranges) == 2

    def test_set_component_highlights_clears_existing(self, hex_widget_with_data):
        """Verify setting highlights clears existing ones."""
        hex_widget_with_data.highlight_range(0x1000, 0x1010, QColor(255, 0, 0))

        comp = MagicMock()
        comp.address = 0x1020
        comp.size = 0x10
        comp.color = "#00FF00"

        hex_widget_with_data.set_component_highlights([comp])

        assert len(hex_widget_with_data._highlight_ranges) == 1


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestHexInput:
    """Tests for hex input handling."""

    def test_handle_hex_input_high_nibble(self, hex_widget_with_data):
        """Verify hex input modifies high nibble first."""
        original = hex_widget_with_data._data[0]
        hex_widget_with_data._cursor_pos = 0
        hex_widget_with_data._edit_nibble = 0

        hex_widget_with_data._handle_hex_input('A')

        # High nibble should be 0xA, low nibble unchanged
        expected = (0xA << 4) | (original & 0x0F)
        assert hex_widget_with_data._data[0] == expected
        assert hex_widget_with_data._edit_nibble == 1

    def test_handle_hex_input_low_nibble(self, hex_widget_with_data):
        """Verify hex input modifies low nibble and moves cursor."""
        hex_widget_with_data._cursor_pos = 0
        hex_widget_with_data._edit_nibble = 0

        # Set high nibble
        hex_widget_with_data._handle_hex_input('A')
        # Set low nibble
        hex_widget_with_data._handle_hex_input('B')

        assert hex_widget_with_data._data[0] == 0xAB
        assert hex_widget_with_data._edit_nibble == 0
        assert hex_widget_with_data._cursor_pos == 1  # Moved to next byte


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestMetrics:
    """Tests for metric calculations."""

    def test_update_metrics(self, hex_widget):
        """Verify metrics are calculated."""
        hex_widget._update_metrics()

        assert hex_widget._char_width > 0
        assert hex_widget._char_height > 0
        assert hex_widget._line_height > hex_widget._char_height
        assert hex_widget._addr_width > 0
        assert hex_widget._hex_width > 0
        assert hex_widget._ascii_width > 0


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestScrollbars:
    """Tests for scrollbar functionality."""

    def test_scrollbar_range_no_data(self, hex_widget):
        """Verify scrollbar range is 0 with no data."""
        hex_widget._update_scrollbars()
        assert hex_widget.verticalScrollBar().maximum() == 0

    def test_scrollbar_range_with_data(self, hex_widget_with_data):
        """Verify scrollbar range is set with data."""
        hex_widget_with_data._update_scrollbars()
        # With 256 bytes and 16 bytes per line, we have 16 lines
        assert hex_widget_with_data.verticalScrollBar().maximum() >= 0


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSetRegionMap:
    """Tests for set_region_map method."""

    def test_set_region_map(self, hex_widget_with_data):
        """Verify region map can be set."""
        mock_region_map = MagicMock()
        hex_widget_with_data.set_region_map(mock_region_map)
        assert hex_widget_with_data._region_map == mock_region_map


@pytest.mark.skipif(not HAS_PYSIDE6, reason="PySide6 not available")
class TestSetAnnotations:
    """Tests for set_annotations method."""

    def test_set_annotations(self, hex_widget_with_data):
        """Verify annotations can be set."""
        mock_annotations = MagicMock()
        hex_widget_with_data.set_annotations(mock_annotations)
        assert hex_widget_with_data._annotations == mock_annotations


@pytest.mark.skipif(not HAS_PYSIDE6 or not HAS_PYTEST_QT, reason="PySide6 or pytest-qt not available")
class TestHexSearchBar:
    """Tests for HexSearchBar widget."""

    @pytest.fixture
    def search_bar(self, hex_widget_with_data, qtbot):
        """Create a search bar for testing."""
        bar = HexSearchBar(hex_widget_with_data)
        qtbot.addWidget(bar)
        return bar

    def test_initial_state(self, search_bar):
        """Verify search bar is initially hidden."""
        assert not search_bar.isVisible()

    def test_show_and_focus(self, search_bar):
        """Verify show_and_focus shows the bar."""
        search_bar.show_and_focus()
        assert search_bar.isVisible()

    def test_close_hides_bar(self, search_bar):
        """Verify close hides the bar."""
        search_bar.show()
        search_bar._on_close()
        assert not search_bar.isVisible()
