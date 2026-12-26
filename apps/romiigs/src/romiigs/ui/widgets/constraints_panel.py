"""ROM Constraints and Space Analysis Panel.

Displays hardware constraint validation, free space analysis, and
component size breakdowns for loaded ROMs.
"""

from typing import Optional

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QTreeWidget, QTreeWidgetItem, QProgressBar, QTextEdit,
    QGroupBox, QFrame, QSplitter, QTabWidget, QScrollArea,
)
from PySide6.QtCore import Qt, Signal, Slot
from PySide6.QtGui import QColor, QFont, QBrush

from ...core.rom_file import RomFile, BankId
from ...core.rom_constraints import (
    ROMConstraintValidator, FreeSpaceAnalyzer, ROM5SpaceAnalyzer,
    UnifiedSpaceAnalyzer, ConstraintViolation, Severity,
    HardwareRegion, ComponentBoundary,
    BANK_FF_REGIONS, BANK_FF_COMPONENT_BOUNDARIES,
)
from romiigs.ui.themes import ThemeManager, ThemeColors


class ConstraintTreeItem(QTreeWidgetItem):
    """Tree item for constraint violations."""

    def __init__(self, violation: ConstraintViolation):
        super().__init__()
        self.violation = violation

        # Set columns: Address, Severity, Message
        self.setText(0, f"${violation.address:04X}")
        self.setText(1, violation.severity.name)
        self.setText(2, violation.message)

        # Color by severity — theme roles keep these legible in both modes.
        theme = ThemeManager.instance().colors
        if violation.severity == Severity.ERROR:
            color = QColor(theme.error)
        elif violation.severity == Severity.WARNING:
            color = QColor(theme.warning)
        else:
            color = QColor(theme.success)

        for col in range(3):
            self.setForeground(col, QBrush(color))


class SpaceBarWidget(QWidget):
    """Visual bar showing space usage."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setFixedHeight(24)
        self._used = 0
        self._total = 1
        self._label = ""

    def set_usage(self, used: int, total: int, label: str = ""):
        self._used = used
        self._total = total if total > 0 else 1
        self._label = label
        self.update()

    def paintEvent(self, event):
        from PySide6.QtGui import QPainter, QPen
        theme = ThemeManager.instance().colors
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)

        rect = self.rect()
        rect.adjust(2, 2, -2, -2)

        # Background
        painter.fillRect(rect, QColor(theme.card_background))

        # Used portion
        used_width = int(rect.width() * (self._used / self._total))
        used_rect = rect.adjusted(0, 0, -(rect.width() - used_width), 0)

        # Color based on usage
        percent = (self._used / self._total) * 100
        if percent > 90:
            color = QColor(theme.error)
        elif percent > 75:
            color = QColor(theme.warning)
        else:
            color = QColor(theme.success)

        painter.fillRect(used_rect, color)

        # Border
        painter.setPen(QPen(QColor(theme.border), 1))
        painter.drawRect(rect)

        # Label
        painter.setPen(QColor(theme.foreground))
        font = painter.font()
        font.setPointSize(9)
        painter.setFont(font)
        text = f"{self._label}: {self._used:,} / {self._total:,} ({percent:.1f}%)"
        painter.drawText(rect, Qt.AlignCenter, text)


class ConstraintsPanel(QWidget):
    """Panel for displaying ROM constraints and space analysis."""

    # Signals
    address_selected = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._rom: Optional[RomFile] = None
        self._validator: Optional[ROMConstraintValidator] = None
        self._space_analyzer: Optional[UnifiedSpaceAnalyzer] = None

        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)
        layout.setSpacing(8)

        # Top: Summary and refresh button
        top_layout = QHBoxLayout()

        self._status_label = QLabel("No ROM loaded")
        self._status_label.setStyleSheet("font-weight: bold; font-size: 12px;")
        top_layout.addWidget(self._status_label)

        top_layout.addStretch()

        self._refresh_btn = QPushButton("Refresh")
        self._refresh_btn.clicked.connect(self._refresh_analysis)
        self._refresh_btn.setEnabled(False)
        top_layout.addWidget(self._refresh_btn)

        layout.addLayout(top_layout)

        # Tabs for different views
        self._tabs = QTabWidget()
        layout.addWidget(self._tabs)

        # Tab 1: Constraints validation
        self._constraints_tab = QWidget()
        self._setup_constraints_tab()
        self._tabs.addTab(self._constraints_tab, "Constraints")

        # Tab 2: Space analysis
        self._space_tab = QWidget()
        self._setup_space_tab()
        self._tabs.addTab(self._space_tab, "Space")

        # Tab 3: Component sizes
        self._components_tab = QWidget()
        self._setup_components_tab()
        self._tabs.addTab(self._components_tab, "Components")

        # Tab 4: Hardware regions reference
        self._regions_tab = QWidget()
        self._setup_regions_tab()
        self._tabs.addTab(self._regions_tab, "Hardware")

    def _setup_constraints_tab(self):
        layout = QVBoxLayout(self._constraints_tab)
        layout.setContentsMargins(4, 4, 4, 4)

        # Validation result summary
        self._validation_summary = QLabel("Run validation to check constraints")
        self._validation_summary.setWordWrap(True)
        layout.addWidget(self._validation_summary)

        # Violations tree
        self._violations_tree = QTreeWidget()
        self._violations_tree.setHeaderLabels(["Address", "Severity", "Message"])
        self._violations_tree.setColumnWidth(0, 80)
        self._violations_tree.setColumnWidth(1, 70)
        self._violations_tree.setRootIsDecorated(False)
        self._violations_tree.itemDoubleClicked.connect(self._on_violation_clicked)
        layout.addWidget(self._violations_tree)

    def _setup_space_tab(self):
        layout = QVBoxLayout(self._space_tab)
        layout.setContentsMargins(4, 4, 4, 4)

        # Overall usage bars
        bars_group = QGroupBox("Bank Usage")
        bars_layout = QVBoxLayout(bars_group)

        self._bank_bars = {}
        for bank in [0xFC, 0xFD, 0xFE, 0xFF]:
            bar = SpaceBarWidget()
            bar.set_usage(0, 65536, f"Bank ${bank:02X}")
            self._bank_bars[bank] = bar
            bars_layout.addWidget(bar)

        # Total bar
        self._total_bar = SpaceBarWidget()
        self._total_bar.set_usage(0, 262144, "Total")
        bars_layout.addWidget(self._total_bar)

        layout.addWidget(bars_group)

        # Free regions list
        free_group = QGroupBox("Largest Free Regions")
        free_layout = QVBoxLayout(free_group)

        self._free_regions_tree = QTreeWidget()
        self._free_regions_tree.setHeaderLabels(["Address", "Size", "Location"])
        self._free_regions_tree.setColumnWidth(0, 100)
        self._free_regions_tree.setColumnWidth(1, 80)
        self._free_regions_tree.setRootIsDecorated(False)
        free_layout.addWidget(self._free_regions_tree)

        layout.addWidget(free_group)

        # ROM5 info (if applicable)
        self._rom5_group = QGroupBox("ROM5 Compression Info")
        rom5_layout = QVBoxLayout(self._rom5_group)
        self._rom5_info = QLabel("Not a ROM5 packed ROM")
        self._rom5_info.setWordWrap(True)
        rom5_layout.addWidget(self._rom5_info)
        self._rom5_group.setVisible(False)
        layout.addWidget(self._rom5_group)

        layout.addStretch()

    def _setup_components_tab(self):
        layout = QVBoxLayout(self._components_tab)
        layout.setContentsMargins(4, 4, 4, 4)

        # Component size tree
        self._components_tree = QTreeWidget()
        self._components_tree.setHeaderLabels(["Component", "Size", "Max", "Used %"])
        self._components_tree.setColumnWidth(0, 150)
        self._components_tree.setColumnWidth(1, 80)
        self._components_tree.setColumnWidth(2, 80)
        self._components_tree.setRootIsDecorated(False)
        layout.addWidget(self._components_tree)

    def _setup_regions_tab(self):
        layout = QVBoxLayout(self._regions_tab)
        layout.setContentsMargins(4, 4, 4, 4)

        # Hardware regions reference
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)

        content = QWidget()
        content_layout = QVBoxLayout(content)

        # CPU Vectors
        vectors_group = QGroupBox("CPU Vectors (65816 Requirement)")
        vectors_layout = QVBoxLayout(vectors_group)
        vectors_text = QLabel(
            "$FFFA-$FFFB  NMI Vector\n"
            "$FFFC-$FFFD  RESET Vector\n"
            "$FFFE-$FFFF  IRQ/BRK Vector"
        )
        vectors_text.setFont(QFont("Consolas", 10))
        vectors_layout.addWidget(vectors_text)
        content_layout.addWidget(vectors_group)

        # Slot ROMs
        slots_group = QGroupBox("Slot ROMs (Hardware Decoded)")
        slots_layout = QVBoxLayout(slots_group)
        slots_text = QLabel(
            "$C100-$C1FF  Slot 1 (Serial Port 1)\n"
            "$C200-$C2FF  Slot 2 (Serial Port 2)\n"
            "$C300-$C3FF  Slot 3 (80-Column)\n"
            "$C400-$C4FF  Slot 4 (Mouse)\n"
            "$C500-$C5FF  Slot 5 (SmartPort)\n"
            "$C600-$C6FF  Slot 6 (Disk II)\n"
            "$C700-$C7FF  Slot 7 (AppleTalk)\n"
            "$C800-$CFFF  Expansion ROM (Shared)"
        )
        slots_text.setFont(QFont("Consolas", 10))
        slots_layout.addWidget(slots_text)
        content_layout.addWidget(slots_group)

        # Component boundaries
        bounds_group = QGroupBox("Component Boundaries (Bank $FF)")
        bounds_layout = QVBoxLayout(bounds_group)
        bounds_text = QLabel(
            "$0000-$1C05  Serial Driver\n"
            "$1C06-$33FF  AppleTalk Patch\n"
            "$3400-$55FF  AD35 Driver\n"
            "$5600-$63FF  SmartPort Driver\n"
            "$6400-$75FF  Diagnostics\n"
            "$7600-$C0FF  Monitor\n"
            "$D000-$F7FF  Applesoft BASIC\n"
            "$F800-$FFF9  Autostart ROM"
        )
        bounds_text.setFont(QFont("Consolas", 10))
        bounds_layout.addWidget(bounds_text)
        content_layout.addWidget(bounds_group)

        content_layout.addStretch()
        scroll.setWidget(content)
        layout.addWidget(scroll)

    def set_rom(self, rom: RomFile):
        """Set the ROM to analyze.

        Args:
            rom: ROM file to analyze
        """
        self._rom = rom
        self._refresh_btn.setEnabled(True)
        self._refresh_analysis()

    def _refresh_analysis(self):
        """Refresh the constraint and space analysis."""
        if not self._rom:
            return

        rom_data = self._rom.data
        self._validator = ROMConstraintValidator(rom_data)
        self._space_analyzer = UnifiedSpaceAnalyzer(rom_data)

        # Run validation
        violations = self._validator.validate_all()
        self._update_constraints_view(violations)

        # Run space analysis
        self._update_space_view()

        # Update components view
        self._update_components_view()

        # Update status
        theme = ThemeManager.instance().colors
        if self._validator.is_valid():
            self._status_label.setText("ROM Valid - No constraint violations")
            self._status_label.setStyleSheet(
                f"font-weight: bold; font-size: 12px; color: {theme.success};"
            )
        else:
            error_count = sum(1 for v in violations if v.severity == Severity.ERROR)
            warning_count = sum(1 for v in violations if v.severity == Severity.WARNING)
            self._status_label.setText(
                f"Issues Found: {error_count} errors, {warning_count} warnings"
            )
            self._status_label.setStyleSheet(
                f"font-weight: bold; font-size: 12px; color: {theme.error};"
            )

    def _update_constraints_view(self, violations: list[ConstraintViolation]):
        """Update the constraints tree with violations."""
        self._violations_tree.clear()

        errors = [v for v in violations if v.severity == Severity.ERROR]
        warnings = [v for v in violations if v.severity == Severity.WARNING]
        infos = [v for v in violations if v.severity == Severity.INFO]

        theme = ThemeManager.instance().colors
        if not violations:
            self._validation_summary.setText(
                "All hardware constraints satisfied.\n"
                "Reset vectors valid, slot ROMs present, no boundary violations."
            )
            self._validation_summary.setStyleSheet(f"color: {theme.success};")
        else:
            self._validation_summary.setText(
                f"Found {len(errors)} error(s), {len(warnings)} warning(s), {len(infos)} info.\n"
                "Double-click an issue to navigate to that address."
            )
            self._validation_summary.setStyleSheet(
                f"color: {theme.error};" if errors else f"color: {theme.warning};"
            )

        for v in violations:
            item = ConstraintTreeItem(v)
            self._violations_tree.addTopLevelItem(item)

    def _update_space_view(self):
        """Update the space analysis view."""
        if not self._rom:
            return

        rom_data = self._rom.data
        analyzer = FreeSpaceAnalyzer(rom_data)

        total_used = 0
        total_free = 0

        # Update bank bars
        for bank in [0xFC, 0xFD, 0xFE, 0xFF]:
            analysis = analyzer.analyze_bank(bank)
            self._bank_bars[bank].set_usage(
                analysis.used_bytes, analysis.total_size, f"Bank ${bank:02X}"
            )
            total_used += analysis.used_bytes
            total_free += analysis.free_bytes

        # Update total bar
        total = total_used + total_free
        self._total_bar.set_usage(total_used, total, "Total ROM")

        # Update free regions list
        self._free_regions_tree.clear()
        bank_ff_analysis = analyzer.analyze_bank(0xFF)

        for region in sorted(
            bank_ff_analysis.free_regions, key=lambda r: r.size, reverse=True
        )[:10]:
            item = QTreeWidgetItem()
            item.setText(0, f"${region.start:04X}-${region.end:04X}")
            item.setText(1, f"{region.size:,} bytes")
            item.setText(2, f"{region.after_component} -> {region.before_component}")
            self._free_regions_tree.addTopLevelItem(item)

        # Check for ROM5
        rom5_analyzer = ROM5SpaceAnalyzer(rom_data)
        if rom5_analyzer.is_rom5:
            self._rom5_group.setVisible(True)
            self._rom5_info.setText(rom5_analyzer.get_packing_recommendations())
        else:
            self._rom5_group.setVisible(False)

    def _update_components_view(self):
        """Update the component sizes view."""
        self._components_tree.clear()

        if not self._rom:
            return

        rom_data = self._rom.data
        analyzer = FreeSpaceAnalyzer(rom_data)
        bank_ff_analysis = analyzer.analyze_bank(0xFF)

        # Add component entries
        for boundary in BANK_FF_COMPONENT_BOUNDARIES:
            item = QTreeWidgetItem()
            item.setText(0, boundary.name)

            # Get actual size from analysis
            actual_size = bank_ff_analysis.component_sizes.get(boundary.name, 0)
            max_size = boundary.max_end - boundary.start + 1

            item.setText(1, f"{actual_size:,}")
            item.setText(2, f"{max_size:,}")

            if actual_size > 0:
                percent = (actual_size / max_size) * 100
                item.setText(3, f"{percent:.1f}%")

                # Color by usage — theme-aware
                theme = ThemeManager.instance().colors
                if percent > 95:
                    color = QColor(theme.error)
                elif percent > 80:
                    color = QColor(theme.warning)
                else:
                    color = QColor(theme.success)
                item.setForeground(3, QBrush(color))
            else:
                item.setText(3, "-")

            self._components_tree.addTopLevelItem(item)

    @Slot(QTreeWidgetItem, int)
    def _on_violation_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle double-click on violation to navigate."""
        if isinstance(item, ConstraintTreeItem):
            # Emit address with bank $FF prefix
            address = 0xFF0000 + item.violation.address
            self.address_selected.emit(address)


class EditConstraintChecker:
    """Helper class to check edit constraints in real-time."""

    def __init__(self, rom_data: bytes):
        self._analyzer = UnifiedSpaceAnalyzer(rom_data)

    def check_resize(self, component: str, new_size: int) -> list[str]:
        """Check if resizing a component would violate constraints.

        Args:
            component: Component name
            new_size: Proposed new size in bytes

        Returns:
            List of warning/error messages
        """
        return self._analyzer.get_edit_constraints(component, new_size)
