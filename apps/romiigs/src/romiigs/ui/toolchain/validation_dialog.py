"""ROM Signature Validation Dialog.

Provides UI for validating ROM signatures and detecting ROM versions.
"""

from pathlib import Path
from typing import Optional

from PySide6.QtWidgets import (
    QDialog, QVBoxLayout, QHBoxLayout,
    QTableWidget, QTableWidgetItem, QHeaderView,
    QLabel, QGroupBox, QGridLayout, QPushButton,
    QProgressBar, QWidget
)
from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QFont

from ...toolchain import SignatureValidator, SignatureResult, SignatureStatus
from romiigs.ui.themes import ThemeManager, ThemeColors


class ValidationResultsTable(QTableWidget):
    """Table showing signature validation results."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self._last_results: list[SignatureResult] = []
        self._setup_table()
        ThemeManager.instance().theme_changed.connect(self._refresh_last_results)

    def _refresh_last_results(self, _colors=None):
        """Re-apply current results with fresh theme colors."""
        if self._last_results:
            self.set_results(self._last_results)

    def _setup_table(self):
        self.setColumnCount(5)
        self.setHorizontalHeaderLabels([
            "Offset", "Status", "Description", "Expected", "Actual"
        ])
        header = self.horizontalHeader()
        header.setSectionResizeMode(0, QHeaderView.Fixed)
        header.setSectionResizeMode(1, QHeaderView.Fixed)
        header.setSectionResizeMode(2, QHeaderView.Stretch)
        header.setSectionResizeMode(3, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(4, QHeaderView.ResizeToContents)
        self.setColumnWidth(0, 70)
        self.setColumnWidth(1, 70)
        self.setAlternatingRowColors(True)
        self.setFont(QFont("Consolas", 9))

    def set_results(self, results: list[SignatureResult]):
        """Populate table with validation results."""
        self._last_results = list(results)
        self.setRowCount(len(results))

        theme = ThemeManager.instance().colors
        status_colors = {
            SignatureStatus.PASS: QColor(theme.success),
            SignatureStatus.FAIL: QColor(theme.error),
            SignatureStatus.INFO: QColor(theme.info),
            SignatureStatus.MISSING: QColor(theme.muted_foreground),
        }
        # Highlight color for failed rows — blend error into the background.
        fail_bg = QColor(theme.error)
        fail_bg.setAlpha(60)

        status_text = {
            SignatureStatus.PASS: "PASS",
            SignatureStatus.FAIL: "FAIL",
            SignatureStatus.INFO: "INFO",
            SignatureStatus.MISSING: "MISSING",
        }

        for i, result in enumerate(results):
            # Offset
            offset_item = QTableWidgetItem(f"${result.offset:04X}")
            offset_item.setTextAlignment(Qt.AlignCenter)
            self.setItem(i, 0, offset_item)

            # Status
            status_item = QTableWidgetItem(status_text[result.status])
            status_item.setTextAlignment(Qt.AlignCenter)
            status_item.setForeground(status_colors[result.status])
            status_item.setFont(QFont("Consolas", 9, QFont.Bold))
            self.setItem(i, 1, status_item)

            # Description
            self.setItem(i, 2, QTableWidgetItem(result.description))

            # Expected
            expected_text = result.expected_hex if result.expected_hex else "-"
            self.setItem(i, 3, QTableWidgetItem(expected_text))

            # Actual
            self.setItem(i, 4, QTableWidgetItem(result.actual_hex))

            # Highlight failed rows
            if result.status == SignatureStatus.FAIL:
                for col in range(5):
                    item = self.item(i, col)
                    if item:
                        item.setBackground(fail_bg)


class SignatureValidationDialog(QDialog):
    """Dialog for validating ROM signatures."""

    def __init__(self, rom_data: Optional[bytes] = None,
                 rom_name: str = "ROM", parent=None):
        super().__init__(parent)
        self.rom_data = rom_data
        self.rom_name = rom_name
        self.validator = SignatureValidator()
        # Tracks current status-label semantic states for theme refresh.
        self._version_role: Optional[str] = None
        self._status_role: Optional[str] = None

        self.setWindowTitle("ROM Signature Validation")
        self.resize(800, 500)
        self._setup_ui()

        ThemeManager.instance().theme_changed.connect(self._on_theme_changed)
        self._apply_label_theme()

        if rom_data:
            self._run_validation()

    def _on_theme_changed(self, _colors: ThemeColors) -> None:
        self._apply_label_theme()

    def _apply_label_theme(self) -> None:
        """Restyle status labels from the current theme + stored role."""
        theme = ThemeManager.instance().colors
        self.lbl_passed.setStyleSheet(
            f"color: {theme.success}; font-weight: bold;"
        )
        self.lbl_failed.setStyleSheet(
            f"color: {theme.error}; font-weight: bold;"
        )
        if self._version_role == "success":
            self.lbl_version.setStyleSheet(f"color: {theme.success};")
        elif self._version_role == "warning":
            self.lbl_version.setStyleSheet(f"color: {theme.diff_modified};")
        if self._status_role == "success":
            self.lbl_status.setStyleSheet(f"color: {theme.success};")
        elif self._status_role == "error":
            self.lbl_status.setStyleSheet(f"color: {theme.error};")

    def _setup_ui(self):
        layout = QVBoxLayout(self)

        # Summary section
        summary_layout = QHBoxLayout()

        # ROM Info
        info_group = QGroupBox("ROM Information")
        info_layout = QGridLayout(info_group)
        self.lbl_name = QLabel(self.rom_name)
        self.lbl_name.setFont(QFont("Arial", 10, QFont.Bold))
        self.lbl_size = QLabel("-")
        self.lbl_version = QLabel("-")
        self.lbl_version.setFont(QFont("Arial", 10, QFont.Bold))

        info_layout.addWidget(QLabel("Name:"), 0, 0)
        info_layout.addWidget(self.lbl_name, 0, 1)
        info_layout.addWidget(QLabel("Size:"), 1, 0)
        info_layout.addWidget(self.lbl_size, 1, 1)
        info_layout.addWidget(QLabel("Version:"), 2, 0)
        info_layout.addWidget(self.lbl_version, 2, 1)
        summary_layout.addWidget(info_group)

        # Validation Summary
        result_group = QGroupBox("Validation Summary")
        result_layout = QGridLayout(result_group)
        self.lbl_total = QLabel("-")
        self.lbl_passed = QLabel("-")
        self.lbl_failed = QLabel("-")
        self.lbl_status = QLabel("-")
        self.lbl_status.setFont(QFont("Arial", 12, QFont.Bold))

        result_layout.addWidget(QLabel("Total:"), 0, 0)
        result_layout.addWidget(self.lbl_total, 0, 1)
        result_layout.addWidget(QLabel("Passed:"), 1, 0)
        result_layout.addWidget(self.lbl_passed, 1, 1)
        result_layout.addWidget(QLabel("Failed:"), 2, 0)
        result_layout.addWidget(self.lbl_failed, 2, 1)
        result_layout.addWidget(self.lbl_status, 3, 0, 1, 2)
        summary_layout.addWidget(result_group)

        layout.addLayout(summary_layout)

        # Results table
        self.results_table = ValidationResultsTable()
        layout.addWidget(self.results_table)

        # Buttons
        btn_layout = QHBoxLayout()
        btn_layout.addStretch()

        btn_close = QPushButton("Close")
        btn_close.setToolTip("Close validation dialog")
        btn_close.clicked.connect(self.accept)
        btn_layout.addWidget(btn_close)

        layout.addLayout(btn_layout)

    def _run_validation(self):
        """Run signature validation on loaded ROM."""
        if not self.rom_data:
            return

        # Update size
        self.lbl_size.setText(f"{len(self.rom_data):,} bytes")

        # Detect version
        version = self.validator.detect_rom_version(self.rom_data)
        if version:
            self.lbl_version.setText(version)
            self._version_role = "success"
        else:
            self.lbl_version.setText("Unknown")
            self._version_role = "warning"

        # Run validation
        results = self.validator.validate_full_rom(self.rom_data)
        summary = self.validator.get_summary(results)

        # Update summary labels
        self.lbl_total.setText(str(summary['total']))
        self.lbl_passed.setText(str(summary['passed']))
        self.lbl_failed.setText(str(summary['failed']))

        if summary['all_passed']:
            self.lbl_status.setText("All signatures valid")
            self._status_role = "success"
        else:
            self.lbl_status.setText(f"{summary['failed']} signature(s) failed!")
            self._status_role = "error"

        self._apply_label_theme()

        # Populate results table
        self.results_table.set_results(results)

    def set_rom_data(self, data: bytes, name: str = "ROM"):
        """Set ROM data and run validation."""
        self.rom_data = data
        self.rom_name = name
        self.lbl_name.setText(name)
        self._run_validation()
