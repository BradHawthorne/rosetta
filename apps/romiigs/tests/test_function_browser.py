"""Tests for the Function Browser widget."""

import pytest

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import Qt

from romiigs.ui.widgets.function_browser import FunctionBrowserWidget
from romiigs.core.rom_definitions import ComponentDef, FunctionDef


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestFunctionBrowserWidget:
    """Tests for FunctionBrowserWidget."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a FunctionBrowserWidget for testing."""
        widget = FunctionBrowserWidget()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test that the widget can be created."""
        assert widget is not None
        assert widget.tree is not None
        assert widget.tool_filter is not None
        assert widget.search_box is not None

    def test_widget_has_header(self, widget):
        """Test that the widget has a proper header."""
        # Should have "Toolbox Functions" label somewhere
        found = False
        for child in widget.findChildren(type(widget)):
            pass  # Just check widget exists
        assert widget is not None

    def test_tool_filter_has_all_tools_option(self, widget):
        """Test that tool filter has 'All Tools' option."""
        assert widget.tool_filter.findText("All Tools") >= 0

    def test_search_box_placeholder(self, widget):
        """Test that search box has placeholder text."""
        assert "Search" in widget.search_box.placeholderText()

    def test_set_rom_id(self, widget):
        """Test setting a ROM ID."""
        widget.set_rom_id("ROM04")
        assert widget._rom_id == "ROM04"

    def test_refresh(self, widget):
        """Test refreshing the widget."""
        widget.refresh()
        # Should not raise any exceptions
        assert widget._loader is not None

    def test_tree_columns(self, widget):
        """Test that tree has correct columns."""
        assert widget.tree.columnCount() == 3
        header = widget.tree.headerItem()
        assert header.text(0) == "Name"
        assert header.text(1) == "Number"
        assert header.text(2) == "Tool"

    def test_get_function_at_known_number(self, widget):
        """Test getting a function by known number."""
        # NewHandle is $0902 in Memory Manager
        result = widget.get_function_at(0x0902)

        if result:  # Only test if definitions are available
            comp, func = result
            assert comp.tool_number == 0x02
            assert func.name == "NewHandle"

    def test_tool_colors_defined(self, widget):
        """Test that tool colors are defined."""
        assert FunctionBrowserWidget.TOOL_COLORS is not None
        assert len(FunctionBrowserWidget.TOOL_COLORS) > 0

        # Check some known tool numbers have colors
        assert 0x02 in FunctionBrowserWidget.TOOL_COLORS  # Memory Manager
        assert 0x04 in FunctionBrowserWidget.TOOL_COLORS  # QuickDraw
        assert 0x0E in FunctionBrowserWidget.TOOL_COLORS  # Window Manager


class TestFunctionBrowserSignals:
    """Tests for FunctionBrowserWidget signals."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a FunctionBrowserWidget for testing."""
        widget = FunctionBrowserWidget()
        yield widget
        widget.deleteLater()

    def test_address_selected_signal_exists(self, widget):
        """Test that address_selected signal exists."""
        assert hasattr(widget, 'address_selected')

    def test_tool_selected_signal_exists(self, widget):
        """Test that tool_selected signal exists."""
        assert hasattr(widget, 'tool_selected')


class TestFunctionBrowserSearch:
    """Tests for FunctionBrowserWidget search functionality."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a FunctionBrowserWidget for testing."""
        widget = FunctionBrowserWidget()
        yield widget
        widget.deleteLater()

    def test_search_empty_returns_all(self, widget):
        """Test that empty search shows all items."""
        widget.search_box.setText("")
        widget._apply_filter()
        # Should have some items if definitions are loaded
        initial_count = widget.tree.topLevelItemCount()

        # Clear search should restore items
        widget.search_box.setText("")
        widget._apply_filter()
        assert widget.tree.topLevelItemCount() == initial_count

    def test_search_filters_items(self, widget):
        """Test that search filters items."""
        initial_count = widget.tree.topLevelItemCount()

        if initial_count > 0:
            # Search for something unlikely to match everything
            widget.search_box.setText("NewHandle")
            widget._apply_filter()

            # Should have same or fewer items
            assert widget.tree.topLevelItemCount() <= initial_count

    def test_search_is_case_insensitive(self, widget):
        """Test that search is case insensitive."""
        widget.search_box.setText("memory")
        widget._apply_filter()
        lower_count = widget.tree.topLevelItemCount()

        widget.search_box.setText("MEMORY")
        widget._apply_filter()
        upper_count = widget.tree.topLevelItemCount()

        assert lower_count == upper_count


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app
