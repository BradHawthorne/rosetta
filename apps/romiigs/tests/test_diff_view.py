"""Tests for ROM comparison dialog (diff_view.py)."""

import pytest
from pathlib import Path
import tempfile

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import Qt

from romiigs.ui.comparison.diff_view import (
    DiffSummaryWidget, DiffRegionsTable, ComponentSummaryTable,
    RomComparisonDialog
)
from romiigs.core.diff_engine import DiffSummary, DiffRegion, DiffType


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestDiffSummaryWidget:
    """Tests for DiffSummaryWidget."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a DiffSummaryWidget for testing."""
        widget = DiffSummaryWidget()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test widget creates successfully."""
        assert widget is not None

    def test_initial_state(self, widget):
        """Test widget shows dashes initially."""
        assert widget.lbl_rom1_name.text() == "-"
        assert widget.lbl_rom2_name.text() == "-"
        assert widget.lbl_match.text() == "-"

    def test_set_summary(self, widget):
        """Test setting summary updates labels."""
        summary = DiffSummary(
            rom1_name="ROM1.bin",
            rom2_name="ROM2.bin",
            rom1_size=262144,
            rom2_size=262144,
            rom1_checksum="abc123",
            rom2_checksum="def456",
            total_bytes_compared=262144,
            identical_bytes=260000,
            modified_bytes=2144,
            added_bytes=0,
            removed_bytes=0,
            regions=[],
        )
        widget.set_summary(summary)

        assert widget.lbl_rom1_name.text() == "ROM1.bin"
        assert widget.lbl_rom2_name.text() == "ROM2.bin"
        assert "262,144" in widget.lbl_rom1_size.text()
        assert widget.lbl_rom1_checksum.text() == "abc123"

    def test_match_percentage_display(self, widget):
        """Test match percentage is displayed correctly."""
        summary = DiffSummary(
            rom1_name="ROM1",
            rom2_name="ROM2",
            rom1_size=1000,
            rom2_size=1000,
            rom1_checksum="",
            rom2_checksum="",
            total_bytes_compared=1000,
            identical_bytes=950,
            modified_bytes=50,
            added_bytes=0,
            removed_bytes=0,
            regions=[],
        )
        widget.set_summary(summary)

        assert "95.00%" in widget.lbl_match.text()

    def test_high_match_green(self, widget):
        """Test high match percentage shows the theme's success color."""
        from romiigs.ui.themes import ThemeManager
        summary = DiffSummary(
            rom1_name="ROM1",
            rom2_name="ROM2",
            rom1_size=100,
            rom2_size=100,
            rom1_checksum="",
            rom2_checksum="",
            total_bytes_compared=100,
            identical_bytes=99,
            modified_bytes=1,
            added_bytes=0,
            removed_bytes=0,
            regions=[],
        )
        widget.set_summary(summary)

        # Style should use the theme's success color (no longer a hardcoded
        # green hex — Phase 10.5 theme-subscription refactor).
        expected = ThemeManager.instance().colors.success
        assert expected.lower() in widget.lbl_match.styleSheet().lower()

    def test_low_match_red(self, widget):
        """Test low match percentage shows the theme's error color."""
        from romiigs.ui.themes import ThemeManager
        summary = DiffSummary(
            rom1_name="ROM1",
            rom2_name="ROM2",
            rom1_size=100,
            rom2_size=100,
            rom1_checksum="",
            rom2_checksum="",
            total_bytes_compared=100,
            identical_bytes=50,
            modified_bytes=50,
            added_bytes=0,
            removed_bytes=0,
            regions=[],
        )
        widget.set_summary(summary)

        expected = ThemeManager.instance().colors.error
        assert expected.lower() in widget.lbl_match.styleSheet().lower()


class TestDiffRegionsTable:
    """Tests for DiffRegionsTable."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a DiffRegionsTable for testing."""
        widget = DiffRegionsTable()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test widget creates successfully."""
        assert widget is not None
        assert widget.columnCount() == 6

    def test_header_labels(self, widget):
        """Test table has correct headers."""
        headers = [widget.horizontalHeaderItem(i).text() for i in range(6)]
        assert "#" in headers
        assert "Address Range" in headers
        assert "Size" in headers
        assert "Component" in headers

    def test_set_regions_empty(self, widget):
        """Test setting empty regions list."""
        widget.set_regions([])
        assert widget.rowCount() == 0

    def test_set_regions_single(self, widget):
        """Test setting single region."""
        region = DiffRegion(
            start_address=0xFF0000,
            end_address=0xFF0010,
            rom1_bytes=bytes(16),
            rom2_bytes=bytes([0xFF] * 16),
            component="Serial",
        )
        widget.set_regions([region])

        assert widget.rowCount() == 1
        assert "$FF0000" in widget.item(0, 1).text()
        assert widget.item(0, 3).text() == "Serial"

    def test_set_regions_multiple(self, widget):
        """Test setting multiple regions."""
        regions = [
            DiffRegion(
                start_address=0xFF0000,
                end_address=0xFF0010,
                rom1_bytes=bytes(16),
                rom2_bytes=bytes([0xFF] * 16),
                component="Serial",
            ),
            DiffRegion(
                start_address=0xFF1000,
                end_address=0xFF1020,
                rom1_bytes=bytes(32),
                rom2_bytes=bytes([0xAA] * 32),
                component="Monitor",
            ),
        ]
        widget.set_regions(regions)

        assert widget.rowCount() == 2
        assert widget.item(0, 3).text() == "Serial"
        assert widget.item(1, 3).text() == "Monitor"

    def test_size_display(self, widget):
        """Test size is displayed correctly."""
        region = DiffRegion(
            start_address=0xFF0000,
            end_address=0xFF1000,
            rom1_bytes=bytes(4096),
            rom2_bytes=bytes([0xFF] * 4096),
            component=None,
        )
        widget.set_regions([region])

        # Size should be 4096 with comma formatting
        assert "4,096" in widget.item(0, 2).text()

    def test_address_stored_in_user_role(self, widget):
        """Test address is stored in user role for navigation."""
        region = DiffRegion(
            start_address=0xFF0000,
            end_address=0xFF0010,
            rom1_bytes=bytes(16),
            rom2_bytes=bytes([0xFF] * 16),
            component=None,
        )
        widget.set_regions([region])

        addr = widget.item(0, 1).data(Qt.UserRole)
        assert addr == 0xFF0000

    def test_address_selected_signal(self, widget, qapp):
        """Test address_selected signal is emitted on click."""
        region = DiffRegion(
            start_address=0xFF0000,
            end_address=0xFF0010,
            rom1_bytes=bytes(16),
            rom2_bytes=bytes([0xFF] * 16),
            component=None,
        )
        widget.set_regions([region])

        signals = []
        widget.address_selected.connect(lambda a1, a2: signals.append((a1, a2)))

        # Simulate cell click
        widget._on_cell_clicked(0, 1)
        qapp.processEvents()

        assert len(signals) == 1
        assert signals[0] == (0xFF0000, 0xFF0000)


class TestComponentSummaryTable:
    """Tests for ComponentSummaryTable."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a ComponentSummaryTable for testing."""
        widget = ComponentSummaryTable()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test widget creates successfully."""
        assert widget is not None
        assert widget.columnCount() == 4

    def test_header_labels(self, widget):
        """Test table has correct headers."""
        headers = [widget.horizontalHeaderItem(i).text() for i in range(4)]
        assert "Component" in headers
        assert "Regions" in headers
        assert "Bytes Changed" in headers

    def test_set_empty_summary(self, widget):
        """Test setting empty summary."""
        widget.set_summary({})
        assert widget.rowCount() == 0

    def test_set_summary(self, widget):
        """Test setting component summary."""
        summary = {
            "Serial": {
                "regions": 3,
                "bytes_changed": 256,
                "addresses": ["$FF0000-$FF0010", "$FF0020-$FF0030"],
            },
            "Monitor": {
                "regions": 1,
                "bytes_changed": 64,
                "addresses": ["$FF7600-$FF7640"],
            },
        }
        widget.set_summary(summary)

        assert widget.rowCount() == 2

    def test_summary_sorted_by_component(self, widget):
        """Test summary is sorted alphabetically by component."""
        summary = {
            "Zebra": {"regions": 1, "bytes_changed": 10, "addresses": []},
            "Alpha": {"regions": 2, "bytes_changed": 20, "addresses": []},
        }
        widget.set_summary(summary)

        # Should be sorted: Alpha before Zebra
        assert widget.item(0, 0).text() == "Alpha"
        assert widget.item(1, 0).text() == "Zebra"


class TestRomComparisonDialog:
    """Tests for RomComparisonDialog."""

    @pytest.fixture
    def dialog(self, qapp):
        """Create a RomComparisonDialog for testing."""
        dialog = RomComparisonDialog()
        yield dialog
        dialog.deleteLater()

    def test_dialog_creation(self, dialog):
        """Test dialog creates successfully."""
        assert dialog is not None
        assert dialog.windowTitle() == "ROM Comparison"

    def test_initial_state(self, dialog):
        """Test dialog initial state."""
        assert dialog.rom1_path is None
        assert dialog.rom2_path is None
        assert dialog.summary is None
        assert not dialog.btn_compare.isEnabled()
        assert not dialog.btn_export.isEnabled()

    def test_with_rom1_path(self, qapp):
        """Test dialog with ROM1 path provided."""
        path = Path("test_rom.bin")
        dialog = RomComparisonDialog(rom1_path=path)

        assert dialog.rom1_path == path
        assert str(path) in dialog.lbl_rom1_path.text()

        dialog.deleteLater()

    def test_compare_button_enabled_with_both_roms(self, dialog):
        """Test compare button enables when both ROMs selected."""
        dialog.rom1_path = Path("rom1.bin")
        dialog._update_compare_button()
        assert not dialog.btn_compare.isEnabled()

        dialog.rom2_path = Path("rom2.bin")
        dialog._update_compare_button()
        assert dialog.btn_compare.isEnabled()

    def test_tabs_exist(self, dialog):
        """Test all expected tabs exist."""
        tab_names = [dialog.tabs.tabText(i) for i in range(dialog.tabs.count())]
        assert "Summary" in tab_names
        assert "Diff Regions" in tab_names
        assert "By Component" in tab_names
        assert "Report" in tab_names

    def test_report_text_readonly(self, dialog):
        """Test report text is read-only."""
        assert dialog.report_text.isReadOnly()


class TestRomComparisonIntegration:
    """Integration tests for ROM comparison workflow."""

    @pytest.fixture
    def temp_roms(self):
        """Create temporary ROM files for testing."""
        with tempfile.TemporaryDirectory() as tmpdir:
            rom1_path = Path(tmpdir) / "rom1.bin"
            rom2_path = Path(tmpdir) / "rom2.bin"

            # Create ROM1 - all zeros
            rom1_data = bytes(1024)
            rom1_path.write_bytes(rom1_data)

            # Create ROM2 - some differences
            rom2_data = bytearray(1024)
            rom2_data[100] = 0xFF
            rom2_data[200] = 0xAA
            rom2_path.write_bytes(bytes(rom2_data))

            yield rom1_path, rom2_path

    def test_full_comparison_workflow(self, qapp, temp_roms):
        """Test full comparison workflow with real files."""
        rom1_path, rom2_path = temp_roms

        dialog = RomComparisonDialog()
        dialog.rom1_path = rom1_path
        dialog.rom2_path = rom2_path
        dialog._update_compare_button()

        # _run_comparison kicks off a QThread worker.  Wait for it.
        dialog._run_comparison()
        assert dialog._compare_worker.wait(5000), "Comparison worker timed out"
        # Drain queued signals that dispatch the result to the UI.
        qapp.processEvents()

        # Check results populated
        assert dialog.summary is not None
        assert dialog.summary.rom1_name == "rom1.bin"
        assert dialog.summary.rom2_name == "rom2.bin"
        assert dialog.summary.modified_bytes == 2  # Two bytes changed
        assert dialog.btn_export.isEnabled()

        # Check report generated
        report = dialog.report_text.toPlainText()
        assert "rom1.bin" in report
        assert "rom2.bin" in report

        dialog.deleteLater()

    def test_export_report(self, qapp, temp_roms):
        """Test export report functionality."""
        rom1_path, rom2_path = temp_roms

        dialog = RomComparisonDialog()
        dialog.rom1_path = rom1_path
        dialog.rom2_path = rom2_path
        dialog._run_comparison()
        assert dialog._compare_worker.wait(5000)
        qapp.processEvents()

        # Check export button is enabled
        assert dialog.btn_export.isEnabled()

        dialog.deleteLater()

    def test_export_patch_button_enabled(self, qapp, temp_roms):
        """Test patch export button is enabled after comparison."""
        rom1_path, rom2_path = temp_roms

        dialog = RomComparisonDialog()
        dialog.rom1_path = rom1_path
        dialog.rom2_path = rom2_path
        dialog._run_comparison()
        assert dialog._compare_worker.wait(5000)
        qapp.processEvents()

        # Check patch export button is enabled
        assert dialog.btn_export_patch.isEnabled()

        dialog.deleteLater()

    def test_export_patch_button_initially_disabled(self, qapp):
        """Test patch export button is disabled initially."""
        dialog = RomComparisonDialog()

        assert not dialog.btn_export_patch.isEnabled()

        dialog.deleteLater()
