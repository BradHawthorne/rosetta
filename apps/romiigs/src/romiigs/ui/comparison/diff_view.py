"""ROM Comparison View Dialog.

Provides a side-by-side diff view for comparing two ROM files,
with component-aware analysis and statistics.
"""

from pathlib import Path
from typing import Optional

from PySide6.QtWidgets import (
    QDialog, QVBoxLayout, QHBoxLayout, QSplitter,
    QTableWidget, QTableWidgetItem, QHeaderView,
    QLabel, QGroupBox, QGridLayout, QPushButton,
    QFileDialog, QProgressBar, QTextEdit, QTabWidget,
    QWidget, QMessageBox
)
from PySide6.QtCore import Qt, Signal, Slot, QThread
from PySide6.QtGui import QColor, QFont

from ...core.diff_engine import DiffEngine, DiffSummary, DiffRegion, generate_diff_markdown
from romiigs.ui.themes import ThemeManager


class DiffSummaryWidget(QWidget):
    """Widget showing diff summary statistics."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self._last_match_pct: Optional[float] = None
        self._setup_ui()
        # Rebuild the match color when Ctrl+T flips the theme.
        ThemeManager.instance().theme_changed.connect(self._refresh_match_color)

    def _refresh_match_color(self) -> None:
        """Re-apply match percentage color from the current theme."""
        if self._last_match_pct is None:
            return
        theme = ThemeManager.instance().colors
        pct = self._last_match_pct
        if pct >= 99:
            color = theme.success
        elif pct >= 95:
            color = theme.warning
        elif pct >= 80:
            color = theme.diff_modified
        else:
            color = theme.error
        self.lbl_match.setStyleSheet(f"color: {color};")

    def _setup_ui(self):
        layout = QHBoxLayout(self)
        layout.setContentsMargins(5, 5, 5, 5)

        # ROM1 Info
        rom1_group = QGroupBox("ROM 1")
        rom1_layout = QGridLayout(rom1_group)
        self.lbl_rom1_name = QLabel("-")
        self.lbl_rom1_size = QLabel("-")
        self.lbl_rom1_checksum = QLabel("-")
        rom1_layout.addWidget(QLabel("Name:"), 0, 0)
        rom1_layout.addWidget(self.lbl_rom1_name, 0, 1)
        rom1_layout.addWidget(QLabel("Size:"), 1, 0)
        rom1_layout.addWidget(self.lbl_rom1_size, 1, 1)
        rom1_layout.addWidget(QLabel("Checksum:"), 2, 0)
        rom1_layout.addWidget(self.lbl_rom1_checksum, 2, 1)
        layout.addWidget(rom1_group)

        # ROM2 Info
        rom2_group = QGroupBox("ROM 2")
        rom2_layout = QGridLayout(rom2_group)
        self.lbl_rom2_name = QLabel("-")
        self.lbl_rom2_size = QLabel("-")
        self.lbl_rom2_checksum = QLabel("-")
        rom2_layout.addWidget(QLabel("Name:"), 0, 0)
        rom2_layout.addWidget(self.lbl_rom2_name, 0, 1)
        rom2_layout.addWidget(QLabel("Size:"), 1, 0)
        rom2_layout.addWidget(self.lbl_rom2_size, 1, 1)
        rom2_layout.addWidget(QLabel("Checksum:"), 2, 0)
        rom2_layout.addWidget(self.lbl_rom2_checksum, 2, 1)
        layout.addWidget(rom2_group)

        # Statistics
        stats_group = QGroupBox("Comparison")
        stats_layout = QGridLayout(stats_group)
        self.lbl_match = QLabel("-")
        # Use the application's default UI font family (not a hardcoded
        # "Arial") so the label tracks the app font; keep it large + bold.
        match_font = QFont(self.font())
        match_font.setPointSize(14)
        match_font.setBold(True)
        self.lbl_match.setFont(match_font)
        self.lbl_identical = QLabel("-")
        self.lbl_modified = QLabel("-")
        self.lbl_regions = QLabel("-")
        stats_layout.addWidget(QLabel("Match:"), 0, 0)
        stats_layout.addWidget(self.lbl_match, 0, 1)
        stats_layout.addWidget(QLabel("Identical:"), 1, 0)
        stats_layout.addWidget(self.lbl_identical, 1, 1)
        stats_layout.addWidget(QLabel("Modified:"), 2, 0)
        stats_layout.addWidget(self.lbl_modified, 2, 1)
        stats_layout.addWidget(QLabel("Regions:"), 3, 0)
        stats_layout.addWidget(self.lbl_regions, 3, 1)
        layout.addWidget(stats_group)

    def set_summary(self, summary: DiffSummary):
        """Update with diff summary data."""
        self.lbl_rom1_name.setText(summary.rom1_name)
        self.lbl_rom1_size.setText(f"{summary.rom1_size:,} bytes")
        self.lbl_rom1_checksum.setText(summary.rom1_checksum)

        self.lbl_rom2_name.setText(summary.rom2_name)
        self.lbl_rom2_size.setText(f"{summary.rom2_size:,} bytes")
        self.lbl_rom2_checksum.setText(summary.rom2_checksum)

        # Color code match percentage using theme roles so Ctrl+T tracks.
        match_pct = summary.match_percentage
        theme = ThemeManager.instance().colors
        if match_pct >= 99:
            color = theme.success
        elif match_pct >= 95:
            color = theme.warning
        elif match_pct >= 80:
            color = theme.diff_modified
        else:
            color = theme.error

        self.lbl_match.setText(f"{match_pct:.2f}%")
        self.lbl_match.setStyleSheet(f"color: {color};")
        # Track the current match pct so theme change can re-apply.
        self._last_match_pct = match_pct

        self.lbl_identical.setText(f"{summary.identical_bytes:,} bytes")
        self.lbl_modified.setText(f"{summary.modified_bytes:,} bytes")
        self.lbl_regions.setText(str(len(summary.regions)))


class DiffRegionsTable(QTableWidget):
    """Table showing diff regions with component info."""

    address_selected = Signal(int, int)  # rom1_addr, rom2_addr

    def __init__(self, parent=None):
        super().__init__(parent)
        self._setup_table()
        self.cellClicked.connect(self._on_cell_clicked)

    def _setup_table(self):
        self.setColumnCount(6)
        self.setHorizontalHeaderLabels([
            "#", "Address Range", "Size", "Component", "Type", "ROM1 Hex"
        ])
        header = self.horizontalHeader()
        header.setSectionResizeMode(0, QHeaderView.Fixed)
        header.setSectionResizeMode(1, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(2, QHeaderView.Fixed)
        header.setSectionResizeMode(3, QHeaderView.Stretch)
        header.setSectionResizeMode(4, QHeaderView.Fixed)
        header.setSectionResizeMode(5, QHeaderView.Stretch)
        self.setColumnWidth(0, 40)
        self.setColumnWidth(2, 60)
        self.setColumnWidth(4, 80)
        self.setAlternatingRowColors(True)
        self.setSelectionBehavior(QTableWidget.SelectRows)

    def set_regions(self, regions: list[DiffRegion]):
        """Populate table with diff regions."""
        self.setRowCount(len(regions))

        for i, region in enumerate(regions):
            # Row number
            self.setItem(i, 0, QTableWidgetItem(str(i + 1)))

            # Address range
            addr_item = QTableWidgetItem(
                f"${region.start_address:06X}-${region.end_address:06X}"
            )
            addr_item.setData(Qt.UserRole, region.start_address)
            self.setItem(i, 1, addr_item)

            # Size
            self.setItem(i, 2, QTableWidgetItem(f"{region.size:,}"))

            # Component
            comp_item = QTableWidgetItem(region.component or "Unknown")
            if region.component:
                comp_item.setBackground(self._get_component_color(region.component))
            self.setItem(i, 3, comp_item)

            # Type
            type_item = QTableWidgetItem(region.diff_type.name)
            self.setItem(i, 4, type_item)

            # Hex preview (first 16 bytes)
            hex_preview = region.rom1_bytes[:16].hex()
            if len(region.rom1_bytes) > 16:
                hex_preview += "..."
            self.setItem(i, 5, QTableWidgetItem(hex_preview))

    def _get_component_color(self, component: str) -> QColor:
        """Get a color for a component name."""
        # Simple hash-based coloring
        colors = [
            "#3498db", "#e74c3c", "#2ecc71", "#f39c12",
            "#9b59b6", "#1abc9c", "#e67e22", "#34495e"
        ]
        idx = hash(component) % len(colors)
        return QColor(colors[idx]).lighter(180)

    def _on_cell_clicked(self, row: int, column: int):
        """Handle cell click - emit address."""
        addr_item = self.item(row, 1)
        if addr_item:
            addr = addr_item.data(Qt.UserRole)
            if addr is not None:
                self.address_selected.emit(addr, addr)


class ComponentSummaryTable(QTableWidget):
    """Table showing changes by component."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self._setup_table()

    def _setup_table(self):
        self.setColumnCount(4)
        self.setHorizontalHeaderLabels([
            "Component", "Regions", "Bytes Changed", "Addresses"
        ])
        header = self.horizontalHeader()
        header.setSectionResizeMode(0, QHeaderView.Stretch)
        header.setSectionResizeMode(1, QHeaderView.Fixed)
        header.setSectionResizeMode(2, QHeaderView.Fixed)
        header.setSectionResizeMode(3, QHeaderView.Stretch)
        self.setColumnWidth(1, 70)
        self.setColumnWidth(2, 100)
        self.setAlternatingRowColors(True)

    def set_summary(self, component_summary: dict):
        """Populate table with component summary."""
        self.setRowCount(len(component_summary))

        for i, (comp, stats) in enumerate(sorted(component_summary.items())):
            self.setItem(i, 0, QTableWidgetItem(comp))
            self.setItem(i, 1, QTableWidgetItem(str(stats['regions'])))
            self.setItem(i, 2, QTableWidgetItem(f"{stats['bytes_changed']:,}"))

            # Show first few addresses
            addrs = stats['addresses'][:3]
            addr_text = ", ".join(addrs)
            if len(stats['addresses']) > 3:
                addr_text += f" (+{len(stats['addresses']) - 3} more)"
            self.setItem(i, 3, QTableWidgetItem(addr_text))


class _ComparisonWorker(QThread):
    """QThread wrapper around DiffEngine.compare_roms.

    Emits `completed(summary)` on success and `failed(error_message)`
    on exception.  Kept alive by the dialog via a `self._compare_worker`
    reference so Qt doesn't GC the thread before it signals finished.
    """

    completed = Signal(object)  # RomDiffSummary
    failed = Signal(str)

    def __init__(self, diff_engine, rom1_path, rom2_path):
        super().__init__()
        self._diff_engine = diff_engine
        self._rom1 = rom1_path
        self._rom2 = rom2_path

    def run(self):
        try:
            summary = self._diff_engine.compare_roms(self._rom1, self._rom2)
        except Exception as e:
            self.failed.emit(str(e))
            return
        self.completed.emit(summary)


class RomComparisonDialog(QDialog):
    """Dialog for comparing two ROM files."""

    def __init__(self, rom1_path: Optional[Path] = None, parent=None):
        super().__init__(parent)
        self.rom1_path = rom1_path
        self.rom2_path: Optional[Path] = None
        self.summary: Optional[DiffSummary] = None
        self.diff_engine = DiffEngine()

        self.setWindowTitle("ROM Comparison")
        self.resize(900, 700)
        self._setup_ui()

        if rom1_path:
            self.lbl_rom1_path.setText(str(rom1_path))

    def _setup_ui(self):
        layout = QVBoxLayout(self)

        # ROM selection area
        select_layout = QHBoxLayout()

        # ROM 1
        rom1_layout = QVBoxLayout()
        rom1_layout.addWidget(QLabel("ROM 1:"))
        self.lbl_rom1_path = QLabel("(Current ROM)" if self.rom1_path else "Not selected")
        self.lbl_rom1_path.setWordWrap(True)
        rom1_layout.addWidget(self.lbl_rom1_path)
        btn_select1 = QPushButton("Browse...")
        btn_select1.setToolTip("Browse for first ROM file to compare")
        btn_select1.clicked.connect(self._select_rom1)
        rom1_layout.addWidget(btn_select1)
        select_layout.addLayout(rom1_layout)

        # ROM 2
        rom2_layout = QVBoxLayout()
        rom2_layout.addWidget(QLabel("ROM 2:"))
        self.lbl_rom2_path = QLabel("Not selected")
        self.lbl_rom2_path.setWordWrap(True)
        rom2_layout.addWidget(self.lbl_rom2_path)
        btn_select2 = QPushButton("Browse...")
        btn_select2.setToolTip("Browse for second ROM file to compare")
        btn_select2.clicked.connect(self._select_rom2)
        rom2_layout.addWidget(btn_select2)
        select_layout.addLayout(rom2_layout)

        # Compare button
        self.btn_compare = QPushButton("Compare")
        self.btn_compare.setToolTip("Compare selected ROM files")
        self.btn_compare.setEnabled(False)
        self.btn_compare.clicked.connect(self._run_comparison)
        select_layout.addWidget(self.btn_compare)

        layout.addLayout(select_layout)

        # Progress bar (hidden initially)
        self.progress = QProgressBar()
        self.progress.setVisible(False)
        layout.addWidget(self.progress)

        # Results tabs
        self.tabs = QTabWidget()
        layout.addWidget(self.tabs)

        # Summary tab
        self.summary_widget = DiffSummaryWidget()
        self.tabs.addTab(self.summary_widget, "Summary")

        # Regions tab
        self.regions_table = DiffRegionsTable()
        self.tabs.addTab(self.regions_table, "Diff Regions")

        # By Component tab
        self.component_table = ComponentSummaryTable()
        self.tabs.addTab(self.component_table, "By Component")

        # Markdown Report tab
        self.report_text = QTextEdit()
        self.report_text.setReadOnly(True)
        self.report_text.setFont(QFont("Consolas", 10))
        self.tabs.addTab(self.report_text, "Report")

        # Button row
        btn_layout = QHBoxLayout()
        btn_layout.addStretch()

        self.btn_export_patch = QPushButton("Export Patch...")
        self.btn_export_patch.setToolTip("Export differences as a patch file")
        self.btn_export_patch.setEnabled(False)
        self.btn_export_patch.clicked.connect(self._export_patch)
        btn_layout.addWidget(self.btn_export_patch)

        self.btn_export = QPushButton("Export Report...")
        self.btn_export.setToolTip("Export comparison report as markdown")
        self.btn_export.setEnabled(False)
        self.btn_export.clicked.connect(self._export_report)
        btn_layout.addWidget(self.btn_export)

        btn_close = QPushButton("Close")
        btn_close.setToolTip("Close comparison dialog")
        btn_close.clicked.connect(self.accept)
        btn_layout.addWidget(btn_close)

        layout.addLayout(btn_layout)

    def _select_rom1(self):
        """Select first ROM file."""
        path, _ = QFileDialog.getOpenFileName(
            self, "Select ROM 1",
            "", "ROM Files (*.bin *.rom);;All Files (*.*)"
        )
        if path:
            self.rom1_path = Path(path)
            self.lbl_rom1_path.setText(str(self.rom1_path))
            self._update_compare_button()

    def _select_rom2(self):
        """Select second ROM file."""
        path, _ = QFileDialog.getOpenFileName(
            self, "Select ROM 2",
            "", "ROM Files (*.bin *.rom);;All Files (*.*)"
        )
        if path:
            self.rom2_path = Path(path)
            self.lbl_rom2_path.setText(str(self.rom2_path))
            self._update_compare_button()

    def _update_compare_button(self):
        """Enable compare button when both ROMs selected."""
        self.btn_compare.setEnabled(
            self.rom1_path is not None and self.rom2_path is not None
        )

    def _run_comparison(self):
        """Run the ROM comparison on a worker thread.

        The engine iterates both 256KB ROMs byte-by-byte plus
        per-component summaries — long enough that running it on the
        UI thread froze the window for several seconds.  We move the
        work onto a QThread and let the indeterminate progress bar
        actually animate while waiting.  Result and error channels
        are separate signals so we can route them to either the
        success-update path or a QMessageBox without branching inside
        the worker.
        """
        if not self.rom1_path or not self.rom2_path:
            return

        self.progress.setVisible(True)
        self.progress.setRange(0, 0)  # Indeterminate
        self.btn_compare.setEnabled(False)

        # Keep a reference on self so Qt doesn't garbage-collect the
        # QThread before it emits finished().
        self._compare_worker = _ComparisonWorker(
            self.diff_engine, self.rom1_path, self.rom2_path
        )
        self._compare_worker.completed.connect(self._on_comparison_completed)
        self._compare_worker.failed.connect(self._on_comparison_failed)
        self._compare_worker.finished.connect(self._compare_worker.deleteLater)
        self._compare_worker.start()

    @Slot(object)
    def _on_comparison_completed(self, summary):
        """Comparison worker succeeded — apply the summary to the UI."""
        self.summary = summary
        self.summary_widget.set_summary(summary)
        self.regions_table.set_regions(summary.regions)
        self.component_table.set_summary(summary.component_summary)

        # Generate markdown report
        report = generate_diff_markdown(summary)
        self.report_text.setPlainText(report)

        self.btn_export.setEnabled(True)
        self.btn_export_patch.setEnabled(True)
        self.tabs.setCurrentIndex(0)
        self.progress.setVisible(False)
        self.btn_compare.setEnabled(True)

    @Slot(str)
    def _on_comparison_failed(self, error_message: str):
        """Comparison worker raised — show a message and reset UI."""
        self.progress.setVisible(False)
        self.btn_compare.setEnabled(True)
        QMessageBox.critical(
            self, "Comparison Error",
            f"Failed to compare ROMs:\n{error_message}"
        )

    def _export_report(self):
        """Export the markdown report to a file."""
        if not self.summary:
            return

        path, _ = QFileDialog.getSaveFileName(
            self, "Export Report",
            f"diff_{self.summary.rom1_name}_vs_{self.summary.rom2_name}.md",
            "Markdown Files (*.md);;All Files (*.*)"
        )
        if path:
            try:
                report = generate_diff_markdown(self.summary)
                Path(path).write_text(report, encoding='utf-8')
                QMessageBox.information(
                    self, "Export Complete",
                    f"Report saved to:\n{path}"
                )
            except Exception as e:
                QMessageBox.critical(
                    self, "Export Error",
                    f"Failed to export report:\n{str(e)}"
                )

    def _export_patch(self):
        """Export a patch file (IPS or BPS format)."""
        if not self.summary or not self.rom1_path or not self.rom2_path:
            return

        # Ask user for format
        from PySide6.QtWidgets import QInputDialog
        formats = ["BPS (recommended)", "IPS (legacy)"]
        format_choice, ok = QInputDialog.getItem(
            self, "Select Patch Format",
            "Choose patch format:",
            formats, 0, False
        )
        if not ok:
            return

        # Determine extension and filter
        if "BPS" in format_choice:
            ext = ".bps"
            file_filter = "BPS Patches (*.bps);;All Files (*.*)"
        else:
            ext = ".ips"
            file_filter = "IPS Patches (*.ips);;All Files (*.*)"

        # Get output path
        default_name = f"patch_{self.summary.rom1_name}_to_{self.summary.rom2_name}{ext}"
        path, _ = QFileDialog.getSaveFileName(
            self, "Export Patch",
            default_name,
            file_filter
        )
        if not path:
            return

        try:
            # Read ROM data
            rom1_data = self.rom1_path.read_bytes()
            rom2_data = self.rom2_path.read_bytes()

            if "BPS" in format_choice:
                from ...core.patch_formats import BPSPatch
                plugin = BPSPatch()
                patch_data = plugin.create_bps_patch(
                    rom1_data, rom2_data,
                    metadata=f"Patch from {self.summary.rom1_name} to {self.summary.rom2_name}"
                )
            else:
                from ...core.patch_formats import IPSPatch
                plugin = IPSPatch()
                patch_data = plugin.create_ips_patch(rom1_data, rom2_data)

            # Write patch file
            Path(path).write_bytes(patch_data)

            QMessageBox.information(
                self, "Export Complete",
                f"Patch saved to:\n{path}\n\nSize: {len(patch_data):,} bytes"
            )
        except Exception as e:
            QMessageBox.critical(
                self, "Export Error",
                f"Failed to export patch:\n{str(e)}"
            )
