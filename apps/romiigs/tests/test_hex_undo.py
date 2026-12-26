"""Tests for hex view undo/redo functionality."""

import pytest

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import Qt
from PySide6.QtTest import QTest

from romiigs.ui.editor.hex_view import HexViewWidget, ByteEditCommand, MultiByteEditCommand


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestByteEditCommand:
    """Tests for ByteEditCommand."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        widget.set_data(bytearray([0x00, 0x11, 0x22, 0x33, 0x44]), base_address=0xFF0000)
        yield widget
        widget.deleteLater()

    def test_byte_edit_command_redo(self, widget):
        """Test that ByteEditCommand redo works."""
        cmd = ByteEditCommand(widget, 1, 0x11, 0xAA)
        cmd.redo()
        assert widget._data[1] == 0xAA

    def test_byte_edit_command_undo(self, widget):
        """Test that ByteEditCommand undo works."""
        cmd = ByteEditCommand(widget, 1, 0x11, 0xAA)
        cmd.redo()
        assert widget._data[1] == 0xAA
        cmd.undo()
        assert widget._data[1] == 0x11


class TestMultiByteEditCommand:
    """Tests for MultiByteEditCommand."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        widget.set_data(bytearray([0x00, 0x11, 0x22, 0x33, 0x44]), base_address=0xFF0000)
        yield widget
        widget.deleteLater()

    def test_multi_byte_edit_redo(self, widget):
        """Test that MultiByteEditCommand redo works."""
        cmd = MultiByteEditCommand(widget, 1, bytes([0x11, 0x22]), bytes([0xAA, 0xBB]))
        cmd.redo()
        assert widget._data[1] == 0xAA
        assert widget._data[2] == 0xBB

    def test_multi_byte_edit_undo(self, widget):
        """Test that MultiByteEditCommand undo works."""
        cmd = MultiByteEditCommand(widget, 1, bytes([0x11, 0x22]), bytes([0xAA, 0xBB]))
        cmd.redo()
        cmd.undo()
        assert widget._data[1] == 0x11
        assert widget._data[2] == 0x22


class TestHexViewUndo:
    """Tests for HexViewWidget undo/redo functionality."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        widget.set_data(bytearray([0x00, 0x11, 0x22, 0x33, 0x44]), base_address=0xFF0000)
        yield widget
        widget.deleteLater()

    def test_edit_byte_with_undo(self, widget):
        """Test editing a byte with undo support."""
        widget.edit_byte(1, 0xAA)
        assert widget._data[1] == 0xAA
        assert widget.can_undo()

    def test_undo_restores_value(self, widget):
        """Test that undo restores the original value."""
        original = widget._data[1]
        widget.edit_byte(1, 0xAA)
        widget.undo()
        assert widget._data[1] == original

    def test_redo_reapplies_change(self, widget):
        """Test that redo reapplies the change."""
        widget.edit_byte(1, 0xAA)
        widget.undo()
        widget.redo()
        assert widget._data[1] == 0xAA

    def test_multiple_undos(self, widget):
        """Test multiple consecutive undos."""
        widget.edit_byte(0, 0xAA)
        widget.edit_byte(1, 0xBB)
        widget.edit_byte(2, 0xCC)

        widget.undo()
        assert widget._data[2] == 0x22  # Restored
        assert widget._data[1] == 0xBB  # Still changed

        widget.undo()
        assert widget._data[1] == 0x11  # Restored

        widget.undo()
        assert widget._data[0] == 0x00  # Restored

    def test_can_undo_initially_false(self, widget):
        """Test that can_undo is false initially."""
        assert not widget.can_undo()

    def test_can_redo_initially_false(self, widget):
        """Test that can_redo is false initially."""
        assert not widget.can_redo()

    def test_can_redo_after_undo(self, widget):
        """Test that can_redo is true after undo."""
        widget.edit_byte(1, 0xAA)
        assert not widget.can_redo()
        widget.undo()
        assert widget.can_redo()

    def test_clear_undo_stack(self, widget):
        """Test clearing the undo stack."""
        widget.edit_byte(1, 0xAA)
        widget.edit_byte(2, 0xBB)
        assert widget.can_undo()

        widget.clear_undo_stack()
        assert not widget.can_undo()
        assert not widget.can_redo()

    def test_edit_bytes_multiple(self, widget):
        """Test editing multiple bytes at once."""
        widget.edit_bytes(1, bytes([0xAA, 0xBB, 0xCC]))
        assert widget._data[1] == 0xAA
        assert widget._data[2] == 0xBB
        assert widget._data[3] == 0xCC

    def test_edit_bytes_undo(self, widget):
        """Test undoing multi-byte edit."""
        widget.edit_bytes(1, bytes([0xAA, 0xBB, 0xCC]))
        widget.undo()
        assert widget._data[1] == 0x11
        assert widget._data[2] == 0x22
        assert widget._data[3] == 0x33

    def test_no_edit_if_same_value(self, widget):
        """Test that editing to same value doesn't create undo entry."""
        widget.edit_byte(1, 0x11)  # Same as current
        assert not widget.can_undo()


class TestHexViewUndoSignals:
    """Tests for undo/redo signals."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        widget.set_data(bytearray([0x00, 0x11, 0x22, 0x33, 0x44]), base_address=0xFF0000)
        yield widget
        widget.deleteLater()

    def test_undo_available_signal(self, widget, qapp):
        """Test that undo_available signal is emitted."""
        signals = []
        widget.undo_available.connect(lambda v: signals.append(('undo', v)))

        widget.edit_byte(1, 0xAA)
        qapp.processEvents()

        assert ('undo', True) in signals

    def test_redo_available_signal(self, widget, qapp):
        """Test that redo_available signal is emitted."""
        signals = []
        widget.redo_available.connect(lambda v: signals.append(('redo', v)))

        widget.edit_byte(1, 0xAA)
        widget.undo()
        qapp.processEvents()

        assert ('redo', True) in signals

    def test_byte_modified_signal(self, widget, qapp):
        """Test that byte_modified signal is emitted on edit."""
        signals = []
        widget.byte_modified.connect(lambda addr, val: signals.append((addr, val)))

        widget.edit_byte(1, 0xAA)
        qapp.processEvents()

        assert (0xFF0001, 0xAA) in signals


class TestHexViewKeyboardEditing:
    """Tests for keyboard-based hex editing."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        widget.set_data(bytearray([0x00, 0x11, 0x22, 0x33, 0x44]), base_address=0xFF0000)
        widget._cursor_pos = 0
        widget.show()
        yield widget
        widget.hide()
        widget.deleteLater()

    def test_hex_input_high_nibble(self, widget):
        """Test entering high nibble via keyboard."""
        widget._cursor_pos = 0
        widget._edit_nibble = 0
        widget._handle_hex_input('A')
        assert widget._data[0] == 0xA0  # High nibble changed
        assert widget._edit_nibble == 1  # Ready for low nibble

    def test_hex_input_low_nibble(self, widget):
        """Test entering low nibble via keyboard."""
        widget._cursor_pos = 0
        widget._edit_nibble = 1
        widget._handle_hex_input('B')
        assert widget._data[0] == 0x0B  # Low nibble changed
        assert widget._edit_nibble == 0  # Reset
        assert widget._cursor_pos == 1  # Moved to next byte

    def test_hex_input_full_byte(self, widget):
        """Test entering a full byte via keyboard."""
        widget._cursor_pos = 1
        widget._edit_nibble = 0
        widget._handle_hex_input('F')
        widget._handle_hex_input('F')
        assert widget._data[1] == 0xFF
        assert widget._cursor_pos == 2  # Moved to next byte

    def test_hex_input_creates_undo(self, widget):
        """Test that hex input creates undo entries."""
        widget._cursor_pos = 0
        widget._handle_hex_input('A')
        assert widget.can_undo()
