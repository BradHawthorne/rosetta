"""ROM Packer UI Panel for ROM5 Development.

Provides a user interface for:
- Analyzing ROM components for packing
- Configuring tier assignments
- Building packed ROMs for hobbyist ROM development
"""

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QProgressBar, QTreeWidget, QTreeWidgetItem, QGroupBox,
    QComboBox, QSpinBox, QTextEdit, QFileDialog, QMessageBox,
    QTabWidget, QSplitter, QHeaderView, QCheckBox
)
from PySide6.QtCore import Qt, Signal, QThread, QObject
from PySide6.QtGui import QColor, QBrush, QFont

from typing import Optional
from pathlib import Path

from ...core.rom_packer import (
    RomPacker, PackedRomLayout, PackerProgress, ToolTier, ComponentPlan
)


class PackerWorker(QObject):
    """Background worker for ROM packing operations."""

    progress_updated = Signal(str, int, int, str)  # phase, current, total, message
    analysis_complete = Signal(object)  # PackedRomLayout
    build_complete = Signal(bytes, str)  # ROM data, report
    error = Signal(str)

    def __init__(self):
        super().__init__()
        self._packer = RomPacker()
        self._cancelled = False

    def analyze(
        self,
        components: list[tuple[str, int, int, bytes]],
        target_size: int
    ) -> None:
        """Analyze components in background thread."""
        try:
            self._cancelled = False
            self._packer.set_progress_callback(self._on_progress)

            layout = self._packer.analyze_components(components, target_size)

            if not self._cancelled:
                self.analysis_complete.emit(layout)
        except Exception as e:
            self.error.emit(str(e))

    def build(self, layout: PackedRomLayout, firmware_data: bytes) -> None:
        """Build packed ROM in background thread."""
        try:
            self._cancelled = False

            rom_data = self._packer.build_packed_rom(layout, firmware_data)
            report = self._packer.generate_report(layout)

            if not self._cancelled:
                self.build_complete.emit(rom_data, report)
        except Exception as e:
            self.error.emit(str(e))

    def cancel(self) -> None:
        """Cancel current operation."""
        self._cancelled = True

    def _on_progress(self, progress: PackerProgress) -> None:
        """Handle progress callback from packer."""
        if not self._cancelled:
            self.progress_updated.emit(
                progress.phase,
                progress.current,
                progress.total,
                progress.message
            )


class TierTreeItem(QTreeWidgetItem):
    """Tree item for a component with tier assignment."""

    TIER_COLORS = {
        ToolTier.TIER1_BOOT: QColor("#4CAF50"),      # Green
        ToolTier.TIER2_COMPRESSED: QColor("#2196F3"), # Blue
        ToolTier.TIER3_DISK: QColor("#FF9800"),       # Orange
        ToolTier.EXCLUDED: QColor("#9E9E9E"),         # Gray
    }

    def __init__(self, plan: ComponentPlan):
        super().__init__()
        self.plan = plan
        self._update_display()

    def _update_display(self) -> None:
        """Update display based on current plan."""
        from romiigs.ui.themes import ThemeManager
        self.setText(0, self.plan.name)
        self.setText(1, f"${self.plan.address:06X}")
        self.setText(2, f"{self.plan.size:,}")

        if self.plan.tier == ToolTier.TIER2_COMPRESSED:
            self.setText(3, f"{self.plan.compressed_size:,}")
            ratio = (1 - self.plan.compressed_size / self.plan.size) * 100
            self.setText(4, f"{ratio:.1f}%")
        else:
            self.setText(3, "-")
            self.setText(4, "-")

        self.setText(5, self.plan.tier.name)

        # Color code by tier; fall back to theme.foreground (rather than
        # #FFFFFF) so unmapped tiers stay legible in Light mode.
        fallback = QColor(ThemeManager.instance().colors.foreground)
        color = self.TIER_COLORS.get(self.plan.tier, fallback)
        for col in range(self.columnCount()):
            self.setForeground(col, QBrush(color))


class PackerPanel(QWidget):
    """ROM Packer panel for ROM5 development."""

    # Signals
    pack_requested = Signal()  # User wants to start packing
    rom_built = Signal(bytes, str)  # ROM data, output path
    layout_ready = Signal(object)  # PackedRomLayout, after a successful Analyze

    def __init__(self, parent: Optional[QWidget] = None):
        super().__init__(parent)
        self._layout: Optional[PackedRomLayout] = None
        self._components: list[tuple[str, int, int, bytes]] = []
        self._firmware_data: bytes = b''
        self._worker: Optional[PackerWorker] = None
        self._worker_thread: Optional[QThread] = None

        self._setup_ui()

    def _setup_ui(self) -> None:
        """Set up the panel UI."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)

        # Header
        header = QHBoxLayout()

        title = QLabel("ROM5 Packer")
        title.setStyleSheet("font-size: 14px; font-weight: bold;")
        header.addWidget(title)

        header.addStretch()

        # Target size selector
        header.addWidget(QLabel("Target:"))
        self._target_combo = QComboBox()
        self._target_combo.addItem("128 KB - ROM5 Lite (ROM 00/01)", 128 * 1024)
        self._target_combo.addItem("256 KB - ROM5 (ROM 03+)", 256 * 1024)
        self._target_combo.addItem("512 KB - ROM5 Extended (Custom PCB)", 512 * 1024)
        self._target_combo.addItem("1 MB - ROM5 Max (Custom PCB)", 1024 * 1024)
        self._target_combo.currentIndexChanged.connect(self._on_target_changed)
        header.addWidget(self._target_combo)

        layout.addLayout(header)

        # Create splitter for main content
        splitter = QSplitter(Qt.Orientation.Vertical)

        # Component tree
        tree_group = QGroupBox("Components")
        tree_layout = QVBoxLayout(tree_group)

        self._tree = QTreeWidget()
        self._tree.setHeaderLabels([
            "Component", "Address", "Size", "Compressed", "Savings", "Tier"
        ])
        self._tree.header().setSectionResizeMode(0, QHeaderView.ResizeMode.Stretch)
        self._tree.header().setSectionResizeMode(1, QHeaderView.ResizeMode.ResizeToContents)
        self._tree.header().setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)
        self._tree.header().setSectionResizeMode(3, QHeaderView.ResizeMode.ResizeToContents)
        self._tree.header().setSectionResizeMode(4, QHeaderView.ResizeMode.ResizeToContents)
        self._tree.header().setSectionResizeMode(5, QHeaderView.ResizeMode.ResizeToContents)
        self._tree.setAlternatingRowColors(True)
        tree_layout.addWidget(self._tree)

        # Tier legend
        legend = QHBoxLayout()
        legend.addWidget(self._create_legend_item("Tier 1 (Boot)", "#4CAF50"))
        legend.addWidget(self._create_legend_item("Tier 2 (Compressed)", "#2196F3"))
        legend.addWidget(self._create_legend_item("Tier 3 (Disk)", "#FF9800"))
        legend.addWidget(self._create_legend_item("Excluded", "#9E9E9E"))
        legend.addStretch()
        tree_layout.addLayout(legend)

        splitter.addWidget(tree_group)

        # Statistics panel
        stats_group = QGroupBox("Layout Statistics")
        stats_layout = QVBoxLayout(stats_group)

        self._stats_text = QTextEdit()
        self._stats_text.setReadOnly(True)
        self._stats_text.setFont(QFont("Consolas", 9))
        self._stats_text.setPlainText("Load a ROM and click 'Analyze' to see packing statistics.")
        stats_layout.addWidget(self._stats_text)

        splitter.addWidget(stats_group)

        layout.addWidget(splitter, 1)

        # Progress bar
        self._progress = QProgressBar()
        self._progress.setVisible(False)
        layout.addWidget(self._progress)

        # Status label (themed muted text; tracks Ctrl+T via the role)
        self._status = QLabel("Ready")
        self._set_status_normal()
        layout.addWidget(self._status)

        # Action buttons
        buttons = QHBoxLayout()

        self._analyze_btn = QPushButton("Analyze")
        self._analyze_btn.setToolTip("Analyze ROM components and create packing plan")
        self._analyze_btn.clicked.connect(self._on_analyze)
        buttons.addWidget(self._analyze_btn)

        self._build_btn = QPushButton("Build ROM")
        self._build_btn.setToolTip("Build packed ROM image")
        self._build_btn.setEnabled(False)
        self._build_btn.clicked.connect(self._on_build)
        buttons.addWidget(self._build_btn)

        buttons.addStretch()

        self._export_btn = QPushButton("Export Report")
        self._export_btn.setEnabled(False)
        self._export_btn.setToolTip("Export packing analysis report to file")
        self._export_btn.clicked.connect(self._on_export_report)
        buttons.addWidget(self._export_btn)

        self._cancel_btn = QPushButton("Cancel")
        self._cancel_btn.setVisible(False)
        self._cancel_btn.setToolTip("Cancel current operation")
        self._cancel_btn.clicked.connect(self._on_cancel)
        buttons.addWidget(self._cancel_btn)

        layout.addLayout(buttons)

    def _set_status_normal(self) -> None:
        """Style the status label as ordinary (muted) text via theme roles."""
        from romiigs.ui.themes import ThemeManager
        c = ThemeManager.instance().colors.muted_foreground
        self._status.setStyleSheet(f"color: {c};")

    def _set_status_error(self) -> None:
        """Style the status label as an error via theme roles."""
        from romiigs.ui.themes import ThemeManager
        c = ThemeManager.instance().colors.error
        self._status.setStyleSheet(f"color: {c};")

    def _create_legend_item(self, text: str, color: str) -> QWidget:
        """Create a legend item with color indicator."""
        widget = QWidget()
        layout = QHBoxLayout(widget)
        layout.setContentsMargins(0, 0, 8, 0)

        indicator = QLabel()
        indicator.setFixedSize(12, 12)
        indicator.setStyleSheet(f"background-color: {color}; border-radius: 2px;")
        layout.addWidget(indicator)

        label = QLabel(text)
        label.setStyleSheet("font-size: 11px;")
        layout.addWidget(label)

        return widget

    def set_components(
        self,
        components: list[tuple[str, int, int, bytes]],
        firmware_data: bytes = b''
    ) -> None:
        """Set components to analyze.

        Args:
            components: List of (name, address, size, data) tuples
            firmware_data: Optional firmware blob
        """
        self._components = components
        self._firmware_data = firmware_data
        self._layout = None

        self._tree.clear()
        self._update_stats_display()

        self._status.setText(f"Loaded {len(components)} components")
        self._analyze_btn.setEnabled(len(components) > 0)
        self._build_btn.setEnabled(False)
        self._export_btn.setEnabled(False)

    def _on_target_changed(self, index: int) -> None:
        """Handle target size change."""
        # Re-analyze if we have a layout
        if self._layout is not None and self._components:
            self._on_analyze()

    def _on_analyze(self) -> None:
        """Start analysis."""
        if not self._components:
            QMessageBox.warning(
                self, "No Components",
                "No components loaded. Please load a ROM first."
            )
            return

        target_size = self._target_combo.currentData()

        # Set up worker thread
        self._worker = PackerWorker()
        self._worker_thread = QThread()
        self._worker.moveToThread(self._worker_thread)

        # Connect signals
        self._worker.progress_updated.connect(self._on_progress)
        self._worker.analysis_complete.connect(self._on_analysis_complete)
        self._worker.error.connect(self._on_error)

        # Start
        self._worker_thread.started.connect(
            lambda: self._worker.analyze(self._components, target_size)
        )

        self._progress.setVisible(True)
        self._progress.setRange(0, 0)  # Indeterminate
        self._cancel_btn.setVisible(True)
        self._analyze_btn.setEnabled(False)
        self._status.setText("Analyzing components...")

        self._worker_thread.start()

    def _on_build(self) -> None:
        """Start building ROM."""
        if self._layout is None:
            return

        if not self._layout.fits_target:
            result = QMessageBox.warning(
                self, "Layout Too Large",
                f"The current layout ({self._layout.total_rom_size:,} bytes) "
                f"exceeds the target size ({self._layout.target_size:,} bytes).\n\n"
                "Build anyway?",
                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No
            )
            if result != QMessageBox.StandardButton.Yes:
                return

        # Get output path
        path, _ = QFileDialog.getSaveFileName(
            self,
            "Save Packed ROM",
            "ROM5.bin",
            "ROM Files (*.bin *.rom);;All Files (*)"
        )

        if not path:
            return

        # Build ROM
        self._progress.setVisible(True)
        self._progress.setRange(0, 0)
        self._cancel_btn.setVisible(True)
        self._build_btn.setEnabled(False)
        self._status.setText("Building packed ROM...")

        # Set up worker for build
        self._worker = PackerWorker()
        self._worker_thread = QThread()
        self._worker.moveToThread(self._worker_thread)

        self._worker.progress_updated.connect(self._on_progress)
        self._worker.build_complete.connect(
            lambda data, report: self._on_build_complete(data, report, path)
        )
        self._worker.error.connect(self._on_error)

        firmware = self._firmware_data if self._firmware_data else bytes(32 * 1024)

        self._worker_thread.started.connect(
            lambda: self._worker.build(self._layout, firmware)
        )
        self._worker_thread.start()

    def _on_export_report(self) -> None:
        """Export analysis report."""
        if self._layout is None:
            return

        path, _ = QFileDialog.getSaveFileName(
            self,
            "Export Report",
            "rom5_report.txt",
            "Text Files (*.txt);;All Files (*)"
        )

        if not path:
            return

        packer = RomPacker()
        report = packer.generate_report(self._layout)

        Path(path).write_text(report)
        self._status.setText(f"Report exported to {path}")

    def _on_cancel(self) -> None:
        """Cancel current operation."""
        if self._worker:
            self._worker.cancel()

        self._cleanup_worker()
        self._status.setText("Cancelled")

    def _on_progress(
        self,
        phase: str,
        current: int,
        total: int,
        message: str
    ) -> None:
        """Handle progress update."""
        if total > 0:
            self._progress.setRange(0, total)
            self._progress.setValue(current)
        else:
            self._progress.setRange(0, 0)

        self._status.setText(f"{phase}: {message}")

    def _on_analysis_complete(self, layout: PackedRomLayout) -> None:
        """Handle analysis completion."""
        self._layout = layout
        self._update_tree()
        self._update_stats_display()

        self._cleanup_worker()

        self._build_btn.setEnabled(True)
        self._export_btn.setEnabled(True)

        # Notify listeners (e.g. the OpenROM export panel) that a packed
        # layout is now available.
        self.layout_ready.emit(layout)

        if layout.fits_target:
            self._status.setText(
                f"Analysis complete - Layout fits with {layout.free_space:,} bytes free"
            )
        else:
            overflow = layout.total_rom_size - layout.target_size
            self._status.setText(
                f"Analysis complete - WARNING: Layout exceeds target by {overflow:,} bytes"
            )
            self._set_status_error()

    def _on_build_complete(
        self,
        rom_data: bytes,
        report: str,
        path: str
    ) -> None:
        """Handle build completion."""
        try:
            Path(path).write_bytes(rom_data)

            # Also save the definition JSON for ROM Explorer
            if self._layout:
                packer = RomPacker()
                definition = packer.generate_definition_json(self._layout)

                import json
                def_path = Path(path).with_suffix('.json')
                def_path.write_text(json.dumps(definition, indent=2))

            self._cleanup_worker()

            self._status.setText(f"ROM saved to {path}")
            self.rom_built.emit(rom_data, path)

            # Show completion dialog
            def_info = f"\nDefinition saved to: {def_path.name}" if self._layout else ""
            QMessageBox.information(
                self, "Build Complete",
                f"Packed ROM saved to:\n{path}\n\n"
                f"Size: {len(rom_data):,} bytes{def_info}"
            )
        except Exception as e:
            self._on_error(str(e))

    def _on_error(self, message: str) -> None:
        """Handle error."""
        self._cleanup_worker()
        self._status.setText(f"Error: {message}")
        self._set_status_error()

        QMessageBox.critical(self, "Error", message)

    def _cleanup_worker(self) -> None:
        """Clean up worker thread."""
        self._progress.setVisible(False)
        self._cancel_btn.setVisible(False)
        self._analyze_btn.setEnabled(len(self._components) > 0)
        self._set_status_normal()

        if self._worker_thread and self._worker_thread.isRunning():
            self._worker_thread.quit()
            self._worker_thread.wait()

        self._worker = None
        self._worker_thread = None

    def _update_tree(self) -> None:
        """Update component tree from layout."""
        self._tree.clear()

        if self._layout is None:
            return

        # Add tier 1 items
        tier1_root = QTreeWidgetItem(["TIER 1 - Boot Essential", "", "", "", "", ""])
        tier1_root.setForeground(0, QBrush(QColor("#4CAF50")))
        tier1_root.setExpanded(True)
        self._tree.addTopLevelItem(tier1_root)

        for plan in self._layout.tier1_components:
            item = TierTreeItem(plan)
            tier1_root.addChild(item)

        # Add tier 2 items
        tier2_root = QTreeWidgetItem(["TIER 2 - Compressed", "", "", "", "", ""])
        tier2_root.setForeground(0, QBrush(QColor("#2196F3")))
        tier2_root.setExpanded(True)
        self._tree.addTopLevelItem(tier2_root)

        for plan in self._layout.tier2_components:
            item = TierTreeItem(plan)
            tier2_root.addChild(item)

        # Add tier 3 items
        tier3_root = QTreeWidgetItem(["TIER 3 - Disk Loaded", "", "", "", "", ""])
        tier3_root.setForeground(0, QBrush(QColor("#FF9800")))
        tier3_root.setExpanded(True)
        self._tree.addTopLevelItem(tier3_root)

        for plan in self._layout.tier3_components:
            item = TierTreeItem(plan)
            tier3_root.addChild(item)

        # Add excluded items
        if self._layout.excluded_components:
            excluded_root = QTreeWidgetItem(["EXCLUDED", "", "", "", "", ""])
            excluded_root.setForeground(0, QBrush(QColor("#9E9E9E")))
            self._tree.addTopLevelItem(excluded_root)

            for plan in self._layout.excluded_components:
                item = TierTreeItem(plan)
                excluded_root.addChild(item)

    def _update_stats_display(self) -> None:
        """Update statistics display."""
        if self._layout is None:
            if self._components:
                total_size = sum(c[2] for c in self._components)
                self._stats_text.setPlainText(
                    f"Components loaded: {len(self._components)}\n"
                    f"Total size: {total_size:,} bytes ({total_size // 1024}KB)\n\n"
                    f"Click 'Analyze' to create a packing plan."
                )
            else:
                self._stats_text.setPlainText(
                    "No ROM loaded.\n\n"
                    "Load a ROM file to analyze components for packing."
                )
            return

        packer = RomPacker()
        report = packer.generate_report(self._layout)
        self._stats_text.setPlainText(report)
