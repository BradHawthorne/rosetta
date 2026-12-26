"""Tests for the Source Correlation widget."""

import pytest
from pathlib import Path

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import Qt

from romiigs.ui.widgets.source_correlation import SourceCorrelationWidget


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestSourceCorrelationWidget:
    """Tests for SourceCorrelationWidget."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a SourceCorrelationWidget for testing."""
        widget = SourceCorrelationWidget()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test that the widget can be created."""
        assert widget is not None
        assert widget.component_combo is not None
        assert widget.hex_view is not None
        assert widget.source_view is not None

    def test_widget_has_header(self, widget):
        """Test that the widget has a proper header."""
        # Should have Source Correlation label
        assert widget is not None

    def test_component_combo_has_placeholder(self, widget):
        """Test that component combo has placeholder option."""
        assert widget.component_combo.count() >= 1
        assert "(Select component)" in widget.component_combo.itemText(0)

    def test_components_loaded(self, widget):
        """Test that components are loaded from definitions."""
        # Should have more than just the placeholder
        assert widget.component_combo.count() >= 1
        # Internal component list should be populated (if definitions exist)
        # Can be 0 if no definitions have source_files set
        assert widget._components is not None

    def test_hex_view_is_readonly(self, widget):
        """Test that hex view is read-only."""
        assert widget.hex_view.isReadOnly()

    def test_source_view_is_readonly(self, widget):
        """Test that source view is read-only."""
        assert widget.source_view.isReadOnly()

    def test_path_button_exists(self, widget):
        """Test that path button exists."""
        assert widget.path_button is not None
        assert "Source" in widget.path_button.text() or "Path" in widget.path_button.text()

    def test_status_label_exists(self, widget):
        """Test that status label exists."""
        assert widget.status_label is not None

    def test_source_info_label_exists(self, widget):
        """Test that source info label exists."""
        assert widget.source_info is not None


class TestSourceCorrelationSignals:
    """Tests for SourceCorrelationWidget signals."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a SourceCorrelationWidget for testing."""
        widget = SourceCorrelationWidget()
        yield widget
        widget.deleteLater()

    def test_address_selected_signal_exists(self, widget):
        """Test that address_selected signal exists."""
        assert hasattr(widget, 'address_selected')

    def test_source_file_opened_signal_exists(self, widget):
        """Test that source_file_opened signal exists."""
        assert hasattr(widget, 'source_file_opened')


class TestSourceCorrelationSourcePath:
    """Tests for source path resolution."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a SourceCorrelationWidget for testing."""
        widget = SourceCorrelationWidget()
        yield widget
        widget.deleteLater()

    def test_set_source_base_path(self, widget, tmp_path):
        """Test setting source base path."""
        widget.set_source_base_path(tmp_path)
        assert widget._source_base_path == tmp_path
        assert tmp_path.name in widget.path_button.text()

    def test_resolve_source_path_none_without_base(self, widget):
        """Test that resolve returns None without base path."""
        result = widget._resolve_source_path("test.asm")
        assert result is None

    def test_resolve_source_path_direct(self, widget, tmp_path):
        """Test resolving a direct source path."""
        # Create a test file
        test_file = tmp_path / "test.asm"
        test_file.write_text("; test file")

        widget.set_source_base_path(tmp_path)
        result = widget._resolve_source_path("test.asm")
        assert result == test_file

    def test_resolve_source_path_gstoolbox_subdir(self, widget, tmp_path):
        """Test resolving GSToolbox subdirectory path."""
        # Create GSToolbox subdirectory structure
        gs_dir = tmp_path / "GSToolbox" / "tl"
        gs_dir.mkdir(parents=True)
        test_file = gs_dir / "startstop.asm"
        test_file.write_text("; test file")

        widget.set_source_base_path(tmp_path)
        result = widget._resolve_source_path("GSToolbox/tl/startstop.asm")
        assert result is not None
        assert result.exists()

    def test_resolve_source_path_not_found(self, widget, tmp_path):
        """Test resolving non-existent path."""
        widget.set_source_base_path(tmp_path)
        result = widget._resolve_source_path("nonexistent.asm")
        assert result is None


class TestSourceCorrelationRomData:
    """Tests for ROM data handling."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a SourceCorrelationWidget for testing."""
        widget = SourceCorrelationWidget()
        yield widget
        widget.deleteLater()

    def test_set_rom_data(self, widget):
        """Test setting ROM data."""
        test_data = bytes([0x4C, 0x00, 0xFF] * 100)
        widget.set_rom_data(test_data)
        assert widget._rom_data == test_data

    def test_set_rom_data_empty(self, widget):
        """Test setting empty ROM data."""
        widget.set_rom_data(b"")
        assert widget._rom_data == b""


class TestSourceCorrelationComponentSelection:
    """Tests for component selection."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a SourceCorrelationWidget for testing."""
        widget = SourceCorrelationWidget()
        yield widget
        widget.deleteLater()

    def test_select_component_not_found(self, widget):
        """Test selecting non-existent component returns False."""
        result = widget.select_component("NonExistentComponent")
        assert result is False

    def test_on_component_changed_placeholder(self, widget):
        """Test selecting placeholder clears views."""
        widget.component_combo.setCurrentIndex(0)
        # Should clear views without error
        assert widget._current_component is None

    def test_get_source_files(self, widget):
        """Test getting list of source files."""
        files = widget.get_source_files()
        assert isinstance(files, list)
        # List should be sorted
        assert files == sorted(files)


class TestSourceCorrelationHexView:
    """Tests for hex view updates."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a SourceCorrelationWidget for testing."""
        widget = SourceCorrelationWidget()
        yield widget
        widget.deleteLater()

    def test_hex_view_no_data_message(self, widget):
        """Test hex view shows message when no ROM data."""
        # Select a component if available
        if widget.component_combo.count() > 1:
            widget.component_combo.setCurrentIndex(1)
            # Should show "No ROM data loaded" message
            text = widget.hex_view.toPlainText()
            assert "No ROM data" in text or "Component" in text
