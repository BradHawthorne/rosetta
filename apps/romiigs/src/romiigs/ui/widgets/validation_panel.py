"""Validation Panel Widget.

Displays round-trip validation results for ROM disassembly accuracy.
"""

from typing import Optional, List

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QTreeWidget, QTreeWidgetItem, QProgressBar, QTextEdit,
    QComboBox, QGroupBox, QFrame, QSplitter, QMessageBox
)
from PySide6.QtCore import Qt, Signal, Slot, QThread
from PySide6.QtGui import QColor, QFont

from ...core.roundtrip_validator import (
    RoundTripValidator, ValidationResult, ValidationIssue, ValidationStatus
)
from ...core.region_map import RegionMap
from ...core.rom_file import RomFile, BankId
from romiigs.ui.themes import ThemeManager, ThemeColors


class ValidationWorker(QThread):
    """Background worker for validation."""

    progress_updated = Signal(int, int)  # current, total
    validation_complete = Signal(object)  # ValidationResult
    error_occurred = Signal(str)

    def __init__(
        self,
        rom_data: bytes,
        base_address: int,
        start_addr: int,
        end_addr: int,
        region_map: Optional[RegionMap] = None,
    ):
        super().__init__()
        self.rom_data = rom_data
        self.base_address = base_address
        self.start_addr = start_addr  # Don't shadow QThread.start()
        self.end_addr = end_addr
        self.region_map = region_map
        self._cancelled = False

    def run(self):
        try:
            validator = RoundTripValidator(self.rom_data, self.base_address)
            result = validator.validate_range(
                self.start_addr,
                self.end_addr,
                region_map=self.region_map,
            )
            if not self._cancelled:
                self.validation_complete.emit(result)
        except Exception as e:
            self.error_occurred.emit(str(e))

    def cancel(self):
        self._cancelled = True


class ValidationPanel(QWidget):
    """Panel for displaying validation results."""

    # Signals
    address_selected = Signal(int)
    validation_finished = Signal(object)  # Emits ValidationResult when complete

    def __init__(self, parent=None):
        super().__init__(parent)
        self._rom: Optional[RomFile] = None
        self._region_map: Optional[RegionMap] = None
        self._result: Optional[ValidationResult] = None
        self._worker: Optional[ValidationWorker] = None

        self._setup_ui()
        ThemeManager.instance().theme_changed.connect(self._apply_theme)
        self._apply_theme()

    def _apply_theme(self) -> None:
        theme = ThemeManager.instance().colors
        # Summary label
        self.summary_label.setStyleSheet(f"""
            QLabel {{
                background: {theme.card_background};
                color: {theme.foreground};
                padding: 12px;
                border-radius: 4px;
            }}
        """)
        # Stat labels: rebuild them with the current theme palette.
        self.passed_label.setStyleSheet(self._stat_style(theme.success))
        self.failed_label.setStyleSheet(self._stat_style(theme.error))
        self.skipped_label.setStyleSheet(self._stat_style(theme.muted_foreground))
        self.warnings_label.setStyleSheet(self._stat_style(theme.warning))
        # Issues tree
        self.issues_tree.setStyleSheet(f"""
            QTreeWidget {{
                background: {theme.card_background};
                color: {theme.foreground};
                border: 1px solid {theme.border};
            }}
            QTreeWidget::item:selected {{
                background: {theme.accent};
            }}
            QTreeWidget::item:hover {{
                background: {theme.hover_background};
            }}
            QHeaderView::section {{
                background: {theme.secondary_background};
                color: {theme.muted_foreground};
                border: none;
                padding: 6px;
            }}
        """)
        # Re-populate to pick up fresh foreground colors on tree items.
        if self._result is not None:
            self._update_summary(self._result)
            self._populate_issues(self._result)

    def _stat_style(self, color: str) -> str:
        theme = ThemeManager.instance().colors
        return f"""
            QLabel {{
                background: {theme.secondary_background};
                color: {color};
                padding: 8px 16px;
                border-radius: 4px;
                font-weight: bold;
            }}
        """

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)
        layout.setSpacing(8)

        # Controls
        controls = QHBoxLayout()

        controls.addWidget(QLabel("Scope:"))
        self.scope_combo = QComboBox()
        self.scope_combo.addItems([
            "Bank $FC",
            "Bank $FD",
            "Bank $FE",
            "Bank $FF",
            "All Banks",
        ])
        self.scope_combo.setCurrentIndex(3)  # Default to Bank $FF
        controls.addWidget(self.scope_combo)

        controls.addStretch()

        self.validate_btn = QPushButton("Validate")
        self.validate_btn.setToolTip("Run validation checks on ROM code and data")
        self.validate_btn.clicked.connect(self._on_validate_clicked)
        controls.addWidget(self.validate_btn)

        self.cancel_btn = QPushButton("Cancel")
        self.cancel_btn.setEnabled(False)
        self.cancel_btn.setToolTip("Cancel validation in progress")
        self.cancel_btn.clicked.connect(self._on_cancel_clicked)
        controls.addWidget(self.cancel_btn)

        layout.addLayout(controls)

        # Progress
        self.progress_bar = QProgressBar()
        self.progress_bar.setVisible(False)
        layout.addWidget(self.progress_bar)

        # Splitter for results
        splitter = QSplitter(Qt.Vertical)
        layout.addWidget(splitter)

        # Summary section
        summary_group = QGroupBox("Summary")
        summary_layout = QVBoxLayout(summary_group)

        self.summary_label = QLabel("No validation run yet")
        self.summary_label.setFont(QFont("Consolas", 10))
        summary_layout.addWidget(self.summary_label)

        # Stats row — stylesheets are applied in _apply_theme().
        stats_layout = QHBoxLayout()

        self.passed_label = QLabel("Passed: 0")
        stats_layout.addWidget(self.passed_label)

        self.failed_label = QLabel("Failed: 0")
        stats_layout.addWidget(self.failed_label)

        self.skipped_label = QLabel("Skipped: 0")
        stats_layout.addWidget(self.skipped_label)

        self.warnings_label = QLabel("Warnings: 0")
        stats_layout.addWidget(self.warnings_label)

        stats_layout.addStretch()
        summary_layout.addLayout(stats_layout)

        splitter.addWidget(summary_group)

        # Issues tree
        issues_group = QGroupBox("Issues")
        issues_layout = QVBoxLayout(issues_group)

        self.issues_tree = QTreeWidget()
        self.issues_tree.setHeaderLabels(["Address", "Status", "Instruction", "Message"])
        self.issues_tree.setColumnWidth(0, 100)
        self.issues_tree.setColumnWidth(1, 80)
        self.issues_tree.setColumnWidth(2, 100)
        self.issues_tree.itemDoubleClicked.connect(self._on_issue_double_clicked)
        issues_layout.addWidget(self.issues_tree)

        splitter.addWidget(issues_group)

        splitter.setSizes([150, 300])

    def _create_stat_label(self, name: str, color: str) -> QLabel:
        """Create a stat display label (legacy — unused now;
        stat labels are created directly in _setup_ui and styled by
        _apply_theme)."""
        label = QLabel(f"{name}: 0")
        label.setStyleSheet(self._stat_style(color))
        return label

    def set_rom(self, rom: RomFile):
        """Set the ROM to validate."""
        self._rom = rom

    def set_region_map(self, region_map: RegionMap):
        """Set the region map for code identification."""
        self._region_map = region_map

    def _on_validate_clicked(self):
        """Start validation."""
        if not self._rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM first.")
            return

        scope = self.scope_combo.currentText()

        # Determine range to validate
        if scope.startswith("Bank $"):
            # Extract bank ID from selection
            bank_hex = scope[-2:]
            bank_id_map = {"FC": BankId.FC, "FD": BankId.FD, "FE": BankId.FE, "FF": BankId.FF}
            bank_id = bank_id_map.get(bank_hex)

            if bank_id and bank_id in self._rom.banks:
                bank = self._rom.banks[bank_id]
                start = bank.address
                end = bank.address + len(bank.data)
                rom_data = bytes(bank.data)
                base_address = bank.address
            else:
                QMessageBox.warning(self, "No Bank", f"Bank ${bank_hex} not available.")
                return
        elif scope == "All Banks":
            # Validate all data - get base address from first bank
            base_address = min(bank.address for bank in self._rom.banks.values()) if self._rom.banks else 0
            start = base_address
            end = start + len(self._rom.data)
            rom_data = bytes(self._rom.data)
        else:
            # For selection/component, we'd need additional context
            QMessageBox.information(
                self, "Not Implemented",
                "Selection and Component validation requires selecting a range first."
            )
            return

        # Start worker
        self._worker = ValidationWorker(
            rom_data, base_address, start_addr=start, end_addr=end, region_map=self._region_map
        )
        self._worker.validation_complete.connect(self._on_validation_complete)
        self._worker.error_occurred.connect(self._on_validation_error)

        self.validate_btn.setEnabled(False)
        self.cancel_btn.setEnabled(True)
        self.progress_bar.setVisible(True)
        self.progress_bar.setRange(0, 0)  # Indeterminate

        self._worker.start()

    def _on_cancel_clicked(self):
        """Cancel validation."""
        if self._worker:
            self._worker.cancel()
            self._worker.wait()
            self._worker = None

        self.validate_btn.setEnabled(True)
        self.cancel_btn.setEnabled(False)
        self.progress_bar.setVisible(False)

    @Slot(object)
    def _on_validation_complete(self, result: ValidationResult):
        """Handle validation completion."""
        self._result = result

        self.validate_btn.setEnabled(True)
        self.cancel_btn.setEnabled(False)
        self.progress_bar.setVisible(False)

        # Update summary
        self._update_summary(result)

        # Populate issues tree
        self._populate_issues(result)

        # Notify listeners that validation finished
        self.validation_finished.emit(result)

    @Slot(str)
    def _on_validation_error(self, error: str):
        """Handle validation error."""
        self.validate_btn.setEnabled(True)
        self.cancel_btn.setEnabled(False)
        self.progress_bar.setVisible(False)

        QMessageBox.critical(self, "Validation Error", f"Error during validation:\n{error}")

    def _update_summary(self, result: ValidationResult):
        """Update the summary display."""
        theme = ThemeManager.instance().colors
        status = "PASS" if result.is_valid else "FAIL"
        status_color = theme.success if result.is_valid else theme.error

        summary = f"""Range: ${result.start_address:06X} - ${result.end_address:06X}
Total Instructions: {result.total_instructions}
Success Rate: {result.success_rate:.1f}%
Status: <span style="color: {status_color}; font-weight: bold;">{status}</span>"""

        self.summary_label.setText(summary)

        # Update stat labels
        self.passed_label.setText(f"Passed: {result.passed}")
        self.failed_label.setText(f"Failed: {result.failed}")
        self.skipped_label.setText(f"Skipped: {result.skipped}")
        self.warnings_label.setText(f"Warnings: {result.warnings}")

    def _populate_issues(self, result: ValidationResult):
        """Populate the issues tree."""
        self.issues_tree.clear()

        # Group by status
        failures = []
        warnings = []
        skipped = []

        for issue in result.issues:
            if issue.status == ValidationStatus.FAIL:
                failures.append(issue)
            elif issue.status == ValidationStatus.WARNING:
                warnings.append(issue)
            elif issue.status == ValidationStatus.SKIP:
                skipped.append(issue)

        theme = ThemeManager.instance().colors
        # Add failures
        if failures:
            fail_root = QTreeWidgetItem(["Failures", f"({len(failures)})", "", ""])
            fail_root.setForeground(0, QColor(theme.error))
            for issue in failures[:100]:  # Limit display
                item = QTreeWidgetItem([
                    issue.hex_address,
                    "FAIL",
                    issue.instruction,
                    issue.message,
                ])
                item.setData(0, Qt.UserRole, issue.address)
                item.setForeground(1, QColor(theme.error))
                fail_root.addChild(item)
            if len(failures) > 100:
                more = QTreeWidgetItem(["", "", "", f"... and {len(failures) - 100} more"])
                fail_root.addChild(more)
            self.issues_tree.addTopLevelItem(fail_root)
            fail_root.setExpanded(True)

        # Add warnings
        if warnings:
            warn_root = QTreeWidgetItem(["Warnings", f"({len(warnings)})", "", ""])
            warn_root.setForeground(0, QColor(theme.warning))
            for issue in warnings[:50]:
                item = QTreeWidgetItem([
                    issue.hex_address,
                    "WARN",
                    issue.instruction,
                    issue.message,
                ])
                item.setData(0, Qt.UserRole, issue.address)
                item.setForeground(1, QColor(theme.warning))
                warn_root.addChild(item)
            if len(warnings) > 50:
                more = QTreeWidgetItem(["", "", "", f"... and {len(warnings) - 50} more"])
                warn_root.addChild(more)
            self.issues_tree.addTopLevelItem(warn_root)

        # Add skipped (collapsed by default)
        if skipped:
            skip_root = QTreeWidgetItem(["Skipped", f"({len(skipped)})", "", ""])
            skip_root.setForeground(0, QColor(theme.muted_foreground))
            for issue in skipped[:20]:
                item = QTreeWidgetItem([
                    issue.hex_address,
                    "SKIP",
                    issue.instruction,
                    issue.message,
                ])
                item.setData(0, Qt.UserRole, issue.address)
                item.setForeground(1, QColor(theme.muted_foreground))
                skip_root.addChild(item)
            if len(skipped) > 20:
                more = QTreeWidgetItem(["", "", "", f"... and {len(skipped) - 20} more"])
                skip_root.addChild(more)
            self.issues_tree.addTopLevelItem(skip_root)

    def _on_issue_double_clicked(self, item: QTreeWidgetItem, column: int):
        """Navigate to issue address on double-click."""
        address = item.data(0, Qt.UserRole)
        if address:
            self.address_selected.emit(address)

    def get_result(self) -> Optional[ValidationResult]:
        """Get the last validation result."""
        return self._result

    def export_report(self) -> str:
        """Export validation report as text."""
        if not self._result:
            return "No validation results to export."

        return self._result.summary()
