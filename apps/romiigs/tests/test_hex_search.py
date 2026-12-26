"""Tests for hex view search functionality."""

import pytest

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication

from romiigs.ui.editor.hex_view import HexViewWidget, HexSearchBar


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestHexViewSearch:
    """Tests for HexViewWidget search functionality."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        # Set some test data
        widget.set_data(bytes([
            0x4C, 0x00, 0xFF, 0x4C, 0x03, 0xFF,  # JMP patterns
            0x48, 0x65, 0x6C, 0x6C, 0x6F,        # "Hello"
            0x00, 0x00, 0x00,
            0x57, 0x6F, 0x72, 0x6C, 0x64,        # "World"
            0x4C, 0x00, 0xFF,                     # Another JMP
        ]), base_address=0xFF0000)
        yield widget
        widget.deleteLater()

    def test_search_hex_single_match(self, widget):
        """Test searching for a hex pattern with single match."""
        count = widget.search("48 65 6C 6C 6F", "hex")  # "Hello"
        assert count == 1
        assert widget.get_current_match_index() == 0

    def test_search_hex_multiple_matches(self, widget):
        """Test searching for a hex pattern with multiple matches."""
        count = widget.search("4C 00 FF", "hex")  # JMP $FF00
        assert count == 2
        assert widget.get_current_match_index() == 0

    def test_search_ascii_case_insensitive(self, widget):
        """Test ASCII search case insensitive."""
        count = widget.search("hello", "ascii", case_sensitive=False)
        assert count == 1

    def test_search_ascii_case_sensitive(self, widget):
        """Test ASCII search case sensitive."""
        count = widget.search("hello", "ascii", case_sensitive=True)
        assert count == 0  # "Hello" not "hello"

        count = widget.search("Hello", "ascii", case_sensitive=True)
        assert count == 1

    def test_search_no_match(self, widget):
        """Test searching for pattern not in data."""
        count = widget.search("DE AD BE EF", "hex")
        assert count == 0
        assert widget.get_current_match_index() == -1

    def test_find_next(self, widget):
        """Test navigating to next match."""
        widget.search("4C 00 FF", "hex")
        assert widget.get_current_match_index() == 0

        widget.find_next()
        assert widget.get_current_match_index() == 1

        # Wrap around
        widget.find_next()
        assert widget.get_current_match_index() == 0

    def test_find_previous(self, widget):
        """Test navigating to previous match."""
        widget.search("4C 00 FF", "hex")
        assert widget.get_current_match_index() == 0

        # Wrap around to last
        widget.find_previous()
        assert widget.get_current_match_index() == 1

        widget.find_previous()
        assert widget.get_current_match_index() == 0

    def test_clear_search(self, widget):
        """Test clearing search results."""
        widget.search("4C 00 FF", "hex")
        assert widget.get_search_match_count() == 2

        widget.clear_search()
        assert widget.get_search_match_count() == 0
        assert widget.get_current_match_index() == -1

    def test_search_empty_pattern(self, widget):
        """Test searching with empty pattern."""
        count = widget.search("", "hex")
        assert count == 0

    def test_search_invalid_hex(self, widget):
        """Test searching with invalid hex pattern."""
        count = widget.search("GG HH", "hex")
        assert count == 0

    def test_search_with_spaces(self, widget):
        """Test hex search with various space formats."""
        count1 = widget.search("4C 00 FF", "hex")
        widget.clear_search()
        count2 = widget.search("4C00FF", "hex")
        widget.clear_search()
        count3 = widget.search("4c 00 ff", "hex")  # lowercase

        assert count1 == count2 == count3 == 2

    def test_search_signal_emitted(self, widget, qapp):
        """Test that search_result signal is emitted."""
        results = []
        widget.search_result.connect(lambda c, t: results.append((c, t)))

        widget.search("4C 00 FF", "hex")

        assert len(results) >= 1
        assert results[-1] == (1, 2)  # First match of 2


class TestHexSearchBar:
    """Tests for HexSearchBar widget."""

    @pytest.fixture
    def widgets(self, qapp):
        """Create HexViewWidget and HexSearchBar for testing."""
        hex_view = HexViewWidget()
        hex_view.set_data(bytes([0x4C, 0x00, 0xFF] * 10), base_address=0xFF0000)
        search_bar = HexSearchBar(hex_view)
        yield hex_view, search_bar
        search_bar.deleteLater()
        hex_view.deleteLater()

    def test_search_bar_creation(self, widgets):
        """Test that search bar can be created."""
        hex_view, search_bar = widgets
        assert search_bar is not None
        assert search_bar._hex_view is hex_view

    def test_search_bar_initially_hidden(self, widgets):
        """Test that search bar is hidden initially."""
        _, search_bar = widgets
        assert not search_bar.isVisible()

    def test_show_and_focus(self, widgets):
        """Test showing and focusing the search bar."""
        _, search_bar = widgets
        search_bar.show_and_focus()
        assert search_bar.isVisible()

    def test_close_clears_search(self, widgets):
        """Test that closing search bar clears results."""
        hex_view, search_bar = widgets
        search_bar._search_input.setText("4C 00 FF")
        search_bar._on_search()
        assert hex_view.get_search_match_count() > 0

        search_bar._on_close()
        assert hex_view.get_search_match_count() == 0
        assert not search_bar.isVisible()


class TestHexSearchEdgeCases:
    """Edge case tests for hex search."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a HexViewWidget for testing."""
        widget = HexViewWidget()
        yield widget
        widget.deleteLater()

    def test_search_no_data(self, widget):
        """Test searching when no data is loaded."""
        count = widget.search("4C 00 FF", "hex")
        assert count == 0

    def test_search_single_byte(self, widget):
        """Test searching for a single byte."""
        widget.set_data(bytes([0x00, 0x4C, 0x00, 0x4C, 0x00]), base_address=0)
        count = widget.search("4C", "hex")
        assert count == 2

    def test_search_entire_data(self, widget):
        """Test searching for pattern that matches entire data."""
        widget.set_data(bytes([0x4C, 0x00, 0xFF]), base_address=0)
        count = widget.search("4C 00 FF", "hex")
        assert count == 1

    def test_overlapping_matches(self, widget):
        """Test that overlapping matches are found."""
        widget.set_data(bytes([0xAA, 0xAA, 0xAA, 0xAA]), base_address=0)
        count = widget.search("AA AA", "hex")
        assert count == 3  # Positions 0, 1, 2
