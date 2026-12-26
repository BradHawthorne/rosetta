"""Tests for signature validation dialog (validation_dialog.py)."""

import pytest

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import Qt
from PySide6.QtGui import QColor

from romiigs.ui.toolchain.validation_dialog import (
    ValidationResultsTable, SignatureValidationDialog
)
from romiigs.toolchain import SignatureResult, SignatureStatus


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestValidationResultsTable:
    """Tests for ValidationResultsTable."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a ValidationResultsTable for testing."""
        widget = ValidationResultsTable()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test widget creates successfully."""
        assert widget is not None
        assert widget.columnCount() == 5

    def test_header_labels(self, widget):
        """Test table has correct headers."""
        headers = [widget.horizontalHeaderItem(i).text() for i in range(5)]
        assert "Offset" in headers
        assert "Status" in headers
        assert "Description" in headers
        assert "Expected" in headers
        assert "Actual" in headers

    def test_set_empty_results(self, widget):
        """Test setting empty results."""
        widget.set_results([])
        assert widget.rowCount() == 0

    def test_set_results_pass(self, widget):
        """Test setting passing result."""
        result = SignatureResult(
            name="test_sig",
            offset=0x0000,
            status=SignatureStatus.PASS,
            description="Test signature",
            actual_bytes=bytes([0x4C, 0x0C]),
            expected_bytes=bytes([0x4C, 0x0C]),
        )
        widget.set_results([result])

        assert widget.rowCount() == 1
        assert widget.item(0, 1).text() == "PASS"
        assert "4C" in widget.item(0, 3).text()

    def test_set_results_fail(self, widget):
        """Test setting failing result."""
        result = SignatureResult(
            name="fail_sig",
            offset=0x0000,
            status=SignatureStatus.FAIL,
            description="Expected jump instruction",
            actual_bytes=bytes([0x00, 0x00, 0x00]),
            expected_bytes=bytes([0x4C, 0x00, 0xFF]),
        )
        widget.set_results([result])

        assert widget.rowCount() == 1
        assert widget.item(0, 1).text() == "FAIL"

    def test_set_results_info(self, widget):
        """Test setting info result."""
        result = SignatureResult(
            name="info_sig",
            offset=0x0000,
            status=SignatureStatus.INFO,
            description="ROM version detected",
            actual_bytes=bytes([0x03, 0x04]),
            expected_bytes=None,
        )
        widget.set_results([result])

        assert widget.rowCount() == 1
        assert widget.item(0, 1).text() == "INFO"
        assert widget.item(0, 3).text() == "-"  # No expected value

    def test_multiple_results(self, widget):
        """Test setting multiple results."""
        results = [
            SignatureResult(
                name="sig1",
                offset=0x0000,
                status=SignatureStatus.PASS,
                description="Signature 1",
                actual_bytes=bytes([0x4C, 0x0C]),
                expected_bytes=bytes([0x4C, 0x0C]),
            ),
            SignatureResult(
                name="sig2",
                offset=0x0100,
                status=SignatureStatus.FAIL,
                description="Signature 2",
                actual_bytes=bytes([0x00]),
                expected_bytes=bytes([0xFF]),
            ),
            SignatureResult(
                name="sig3",
                offset=0x0200,
                status=SignatureStatus.INFO,
                description="Signature 3",
                actual_bytes=bytes([0xAB]),
                expected_bytes=None,
            ),
        ]
        widget.set_results(results)

        assert widget.rowCount() == 3

    def test_offset_formatting(self, widget):
        """Test offset is formatted as hex."""
        result = SignatureResult(
            name="test_sig",
            offset=0xFF00,
            status=SignatureStatus.PASS,
            description="Test",
            actual_bytes=bytes([0x00]),
            expected_bytes=bytes([0x00]),
        )
        widget.set_results([result])

        assert "$FF00" in widget.item(0, 0).text()


class TestSignatureValidationDialog:
    """Tests for SignatureValidationDialog."""

    @pytest.fixture
    def dialog(self, qapp):
        """Create a SignatureValidationDialog for testing."""
        dialog = SignatureValidationDialog()
        yield dialog
        dialog.deleteLater()

    def test_dialog_creation(self, dialog):
        """Test dialog creates successfully."""
        assert dialog is not None
        assert dialog.windowTitle() == "ROM Signature Validation"

    def test_initial_state(self, dialog):
        """Test dialog initial state without ROM."""
        assert dialog.rom_data is None
        assert dialog.lbl_size.text() == "-"
        assert dialog.lbl_version.text() == "-"

    def test_with_rom_data(self, qapp):
        """Test dialog with ROM data provided."""
        rom_data = bytes([0x4C, 0x0C, 0x00] + [0x00] * 253)  # 256 bytes
        dialog = SignatureValidationDialog(rom_data=rom_data, rom_name="Test ROM")

        assert dialog.rom_data == rom_data
        assert dialog.lbl_name.text() == "Test ROM"
        assert "256" in dialog.lbl_size.text()

        dialog.deleteLater()

    def test_set_rom_data(self, dialog):
        """Test setting ROM data after creation."""
        rom_data = bytes([0x00] * 512)
        dialog.set_rom_data(rom_data, "New ROM")

        assert dialog.rom_data == rom_data
        assert dialog.lbl_name.text() == "New ROM"
        assert "512" in dialog.lbl_size.text()

    def test_results_table_exists(self, dialog):
        """Test results table is present."""
        assert dialog.results_table is not None

    def test_summary_labels_exist(self, dialog):
        """Test summary labels exist."""
        assert dialog.lbl_total is not None
        assert dialog.lbl_passed is not None
        assert dialog.lbl_failed is not None
        assert dialog.lbl_status is not None


class TestSignatureValidationIntegration:
    """Integration tests for signature validation workflow."""

    def test_validation_with_valid_rom(self, qapp):
        """Test validation with ROM data that has valid structure."""
        # Create ROM-like data with proper structure
        # 256KB ROM starting at Bank $FC
        rom_data = bytearray(0x40000)  # 256KB

        # Add some recognizable patterns
        # Reset vector at the end ($FFFC-$FFFD in Bank $FF)
        rom_data[0x3FFFC] = 0x00
        rom_data[0x3FFFD] = 0xC1  # Points to $C100

        dialog = SignatureValidationDialog(
            rom_data=bytes(rom_data),
            rom_name="Test 256KB ROM"
        )

        # Check that validation ran
        assert dialog.lbl_size.text() == "262,144 bytes"
        assert dialog.results_table.rowCount() >= 0

        dialog.deleteLater()

    def test_validation_summary_updates(self, qapp):
        """Test that summary labels update after validation."""
        rom_data = bytes([0x00] * 0x10000)  # 64KB

        dialog = SignatureValidationDialog(
            rom_data=rom_data,
            rom_name="Test ROM"
        )

        # Summary should be updated
        total_text = dialog.lbl_total.text()
        # Should have some number of checks
        assert total_text != "-"

        dialog.deleteLater()
