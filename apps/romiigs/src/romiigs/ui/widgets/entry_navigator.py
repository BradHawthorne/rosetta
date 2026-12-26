"""Entry Point Navigator widget for quick navigation to known entry points.

Enhanced to dynamically load entry points from JSON annotations in the
markdown documentation files, while keeping fallback hardcoded defaults.
"""

from typing import Optional
from dataclasses import dataclass
from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QTreeWidget, QTreeWidgetItem,
    QLineEdit, QLabel, QPushButton, QComboBox, QGroupBox, QTabWidget
)
from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QFont, QColor

from ...core.rom_file import RomFile, BankId
from ...core.component import Component, KNOWN_COMPONENTS
from ...core.annotations import AnnotationLoader, RomAnnotations, RichEntryPoint, DataStructure
from romiigs.ui.themes import ThemeAwareMixin, ThemeColors


@dataclass
class EntryPoint:
    """Definition of a known entry point."""
    address: int
    name: str
    component: str
    calling_conv: str
    description: str = ""
    doc_ref: str = ""


# Known entry points from documentation (verified against ENTRY_POINTS.md)
# Source: system6/reference/annotated_601/GSFirmware/ENTRY_POINTS.md
KNOWN_ENTRY_POINTS = [
    # Serial Driver ($FF0000)
    EntryPoint(0xFF0000, "BASIC_ENTRY", "Serial", "A=char, X=slot",
               "BASIC PR#1/PR#2 character output", "Serial/Serial.md"),
    EntryPoint(0xFF0003, "PASCAL_ENTRY", "Serial", "A=cmd, X=slot",
               "Pascal device protocol (Init/Read/Write/Status)", "Serial/Serial.md"),
    EntryPoint(0xFF0006, "EXT_ENTRY", "Serial", "A=func, XY=params",
               "Extended interface (deprecated)", "Serial/Serial.md"),
    EntryPoint(0xFF0009, "ATDEQ_ENTRY", "Serial", "(internal)",
               "AppleTalk dequeue coordination", "Serial/Serial.md"),
    EntryPoint(0xFF000C, "MAIN_DISPATCH", "Serial", "(internal)",
               "Main Serial dispatch routine", "Serial/serialdrvr.aii.md"),

    # SmartPort Driver ($FF5600)
    EntryPoint(0xFF5600, "SP_DISPATCH", "SmartPort", "Inline params after JSR",
               "SmartPort main dispatch", "SmartPort/SmartPort.md"),
    EntryPoint(0xFF5603, "SP_STATUS", "SmartPort", "Inline params",
               "SmartPort status call", "SmartPort/SmartPort.md"),
    EntryPoint(0xFF5606, "SP_READWRITE", "SmartPort", "Inline params",
               "SmartPort read/write call", "SmartPort/SmartPort.md"),

    # Diagnostics ($FF6400)
    EntryPoint(0xFF6400, "DIAG_ENTRY", "Diagnostics", "None",
               "Power-On Self Test entry", "Diagnostics/Diagnostics.md"),

    # Monitor ($FF7600)
    EntryPoint(0xFF7600, "MONITOR_ENTRY", "Monitor", "None",
               "ROM Monitor cold start", "Monitor/Monitor.md"),
    EntryPoint(0xFFC074, "IRQHANDLER", "Monitor", "(interrupt)",
               "Master interrupt dispatcher", "Monitor/interrupt.aii.md"),
    EntryPoint(0xFFFA62, "RESET_HANDLER", "Monitor", "(hardware)",
               "Reset vector target", "Monitor/autostart.aii.md"),

    # Applesoft BASIC ($FFD000)
    EntryPoint(0xFFD000, "APPLESOFT_COLD", "Applesoft", "None",
               "Applesoft BASIC cold start", "Applesoft/Applesoft.md"),
    EntryPoint(0xFFD003, "APPLESOFT_WARM", "Applesoft", "None",
               "Applesoft warm start (keep program)", "Applesoft/Applesoft.md"),

    # Slot ROM Entry Points ($FFC100-$FFC7FF)
    EntryPoint(0xFFC100, "C1XX_ENTRY", "Serial", "Slot protocol",
               "Slot 1 (Modem Port) ROM page", "Serial/port1.aii.md"),
    EntryPoint(0xFFC105, "C1XX_PASCAL", "Serial", "A=cmd",
               "Slot 1 Pascal device entry", "Serial/port1.aii.md"),
    EntryPoint(0xFFC200, "C2XX_ENTRY", "Serial", "Slot protocol",
               "Slot 2 (Printer Port) ROM page", "Serial/port2.aii.md"),
    EntryPoint(0xFFC205, "C2XX_PASCAL", "Serial", "A=cmd",
               "Slot 2 Pascal device entry", "Serial/port2.aii.md"),
    EntryPoint(0xFFC300, "C3XX_ENTRY", "Monitor", "Slot protocol",
               "Slot 3 (80-column text) ROM page", "Monitor/C3XXCODE.aii.md"),
    EntryPoint(0xFFC400, "C4XX_ENTRY", "Monitor", "Slot protocol",
               "Slot 4 (Mouse) ROM page", "Monitor/C4XXCODE.aii.md"),
    EntryPoint(0xFFC405, "C4XX_READMOUSE", "Monitor", "None",
               "Read mouse position/button", "Monitor/C4XXCODE.aii.md"),
    EntryPoint(0xFFC500, "C5XX_ENTRY", "SmartPort", "Slot protocol",
               "Slot 5 (SmartPort) ROM page", "SmartPort/C5XXcode.aii.md"),
    EntryPoint(0xFFC505, "C5XX_PRODOS", "SmartPort", "ProDOS protocol",
               "Slot 5 ProDOS device entry", "SmartPort/C5XXcode.aii.md"),
    EntryPoint(0xFFC600, "C6XX_ENTRY", "SmartPort", "Boot protocol",
               "Slot 6 (Disk II) boot ROM page", "SmartPort/C6XXcode.aii.md"),
    EntryPoint(0xFFC700, "C7XX_ENTRY", "ATALK", "Slot protocol",
               "Slot 7 (AppleTalk) ROM page", "ATALK/PORT7.aii.md"),

    # 65816 CPU Vectors (top of Bank $FF)
    EntryPoint(0xFFFFE4, "NATIVE_COP", "Vectors", "Native mode",
               "Native COP instruction vector", "Monitor/autostart.aii.md"),
    EntryPoint(0xFFFFE6, "NATIVE_BRK", "Vectors", "Native mode",
               "Native BRK instruction vector", "Monitor/autostart.aii.md"),
    EntryPoint(0xFFFFEA, "NATIVE_NMI", "Vectors", "Native mode",
               "Native non-maskable interrupt", "Monitor/autostart.aii.md"),
    EntryPoint(0xFFFFEE, "NATIVE_IRQ", "Vectors", "Native mode",
               "Native interrupt request", "Monitor/autostart.aii.md"),
    EntryPoint(0xFFFFF4, "EMU_COP", "Vectors", "Emulation mode",
               "Emulation COP instruction vector", "Monitor/autostart.aii.md"),
    EntryPoint(0xFFFFFA, "EMU_NMI", "Vectors", "Emulation mode",
               "Emulation non-maskable interrupt", "Monitor/autostart.aii.md"),
    EntryPoint(0xFFFFFC, "EMU_RESET", "Vectors", "→ $FFFA62",
               "Emulation RESET vector (→ RESET_HANDLER)", "Monitor/autostart.aii.md"),
    EntryPoint(0xFFFFFE, "EMU_IRQ", "Vectors", "→ $FFC074",
               "Emulation IRQ vector (→ IRQHANDLER)", "Monitor/autostart.aii.md"),
]


@dataclass
class DataStructureEntry:
    """Display wrapper for data structure from annotations."""
    address: int
    name: str
    component: str
    size: int
    fields: dict

    @property
    def description(self) -> str:
        return f"{self.size} bytes, {len(self.fields)} fields"


class EntryNavigatorWidget(ThemeAwareMixin, QWidget):
    """
    Widget for browsing and navigating to known entry points and data structures.

    Features:
    - List of all known entry points with filtering
    - Data structures tab showing RAM/ROM structures
    - Click to navigate to address
    - Shows calling convention and documentation reference
    - Filter by component
    - Dynamically loads from JSON annotations in markdown docs
    """

    address_selected = Signal(int)  # Emitted when user selects an entry point
    doc_requested = Signal(str)     # Emitted when user wants to view documentation

    def __init__(self, parent=None):
        super().__init__(parent)
        self._rom: Optional[RomFile] = None
        self._entry_points = KNOWN_ENTRY_POINTS.copy()
        self._data_structures: list[DataStructureEntry] = []
        self._annotations: Optional[RomAnnotations] = None
        self._setup_ui()
        self._load_annotations()
        self._populate_tree()
        self._populate_structures()
        self._subscribe_theme()

    def _apply_theme(self, colors: ThemeColors) -> None:
        """Restyle theme-dependent labels."""
        if hasattr(self, "info_doc_ref"):
            self.info_doc_ref.setStyleSheet(f"color: {colors.link};")
        if hasattr(self, "fields_label"):
            self.fields_label.setStyleSheet(f"color: {colors.muted_foreground};")

    def _load_annotations(self):
        """Load entry points and data structures from JSON annotations."""
        try:
            loader = AnnotationLoader()
            self._annotations = loader.load_all_annotations()

            # Merge rich entry points from annotations
            seen_addresses = {ep.address for ep in self._entry_points}
            for rep in self._annotations.rich_entry_points:
                if rep.address not in seen_addresses:
                    # Convert RichEntryPoint to EntryPoint for display
                    conv = rep.convention
                    if rep.inputs:
                        conv = ", ".join(f"{k}={v}" for k, v in rep.inputs.items())
                    ep = EntryPoint(
                        address=rep.address,
                        name=rep.name,
                        component=rep.component,
                        calling_conv=conv,
                        description=rep.purpose,
                        doc_ref=f"{rep.component}/{rep.component}.md"
                    )
                    self._entry_points.append(ep)
                    seen_addresses.add(rep.address)

            # Load data structures
            for ds in self._annotations.data_structures:
                entry = DataStructureEntry(
                    address=ds.address,
                    name=ds.name,
                    component=ds.component,
                    size=ds.size,
                    fields=ds.fields
                )
                self._data_structures.append(entry)

        except Exception as e:
            print(f"Warning: Could not load annotations: {e}")

    def _setup_ui(self):
        """Set up the widget UI."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(5, 5, 5, 5)
        layout.setSpacing(5)

        # Tab widget for Entry Points vs Data Structures
        self.tab_widget = QTabWidget()
        layout.addWidget(self.tab_widget)

        # === Entry Points Tab ===
        ep_tab = QWidget()
        ep_layout = QVBoxLayout(ep_tab)

        # Filter row
        filter_layout = QHBoxLayout()

        self.filter_combo = QComboBox()
        self.filter_combo.addItem("All Components")
        components = sorted(set(ep.component for ep in self._entry_points))
        for comp in components:
            self.filter_combo.addItem(comp)
        self.filter_combo.currentTextChanged.connect(self._apply_filter)
        filter_layout.addWidget(self.filter_combo)

        self.search_box = QLineEdit()
        self.search_box.setPlaceholderText("Search...")
        self.search_box.textChanged.connect(self._apply_filter)
        filter_layout.addWidget(self.search_box)

        ep_layout.addLayout(filter_layout)

        # Entry point tree
        self.tree = QTreeWidget()
        self.tree.setHeaderLabels(["Address", "Name", "Convention"])
        self.tree.setFont(QFont("Consolas", 9))
        self.tree.setStyleSheet("""
            QTreeWidget::item { padding: 0px 2px; margin: 0px; }
        """)
        self.tree.setIndentation(10)
        # Configure header - Address/Convention fit content, Name stretches
        from PySide6.QtWidgets import QHeaderView
        self.tree.header().setMinimumSectionSize(10)  # Allow tight columns
        self.tree.header().setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)  # Address fits
        self.tree.header().setSectionResizeMode(1, QHeaderView.ResizeMode.Stretch)  # Name stretches
        self.tree.header().setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)  # Convention fits
        self.tree.setAlternatingRowColors(True)
        self.tree.itemClicked.connect(self._on_item_clicked)
        self.tree.itemDoubleClicked.connect(self._on_item_double_clicked)
        ep_layout.addWidget(self.tree)

        self.tab_widget.addTab(ep_tab, "Entry Points")

        # === Data Structures Tab ===
        ds_tab = QWidget()
        ds_layout = QVBoxLayout(ds_tab)

        # Filter row for structures
        ds_filter_layout = QHBoxLayout()

        self.ds_filter_combo = QComboBox()
        self.ds_filter_combo.addItem("All Components")
        self.ds_filter_combo.currentTextChanged.connect(self._apply_ds_filter)
        ds_filter_layout.addWidget(self.ds_filter_combo)

        self.ds_search_box = QLineEdit()
        self.ds_search_box.setPlaceholderText("Search structures...")
        self.ds_search_box.textChanged.connect(self._apply_ds_filter)
        ds_filter_layout.addWidget(self.ds_search_box)

        ds_layout.addLayout(ds_filter_layout)

        # Data structures tree
        self.ds_tree = QTreeWidget()
        self.ds_tree.setHeaderLabels(["Address", "Name", "Size"])
        self.ds_tree.setFont(QFont("Consolas", 9))
        self.ds_tree.setStyleSheet("""
            QTreeWidget::item { padding: 0px 2px; margin: 0px; }
        """)
        self.ds_tree.setIndentation(10)
        # Configure header - Address/Size fit content, Name stretches
        self.ds_tree.header().setMinimumSectionSize(10)  # Allow tight columns
        self.ds_tree.header().setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)  # Address fits
        self.ds_tree.header().setSectionResizeMode(1, QHeaderView.ResizeMode.Stretch)  # Name stretches
        self.ds_tree.header().setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)  # Size fits
        self.ds_tree.setAlternatingRowColors(True)
        self.ds_tree.itemClicked.connect(self._on_ds_item_clicked)
        self.ds_tree.itemDoubleClicked.connect(self._on_ds_item_double_clicked)
        ds_layout.addWidget(self.ds_tree)

        self.tab_widget.addTab(ds_tab, "Data Structures")

        # Info panel (shared)
        info_group = QGroupBox("Details")
        info_layout = QVBoxLayout(info_group)

        self.info_description = QLabel("")
        self.info_description.setWordWrap(True)
        info_layout.addWidget(self.info_description)

        self.info_doc_ref = QLabel("")
        info_layout.addWidget(self.info_doc_ref)

        # Fields list for data structures
        self.fields_label = QLabel("")
        self.fields_label.setWordWrap(True)
        self.fields_label.setFont(QFont("Consolas", 8))
        info_layout.addWidget(self.fields_label)

        # Buttons
        btn_layout = QHBoxLayout()
        self.btn_goto = QPushButton("Go to Address")
        self.btn_goto.setToolTip("Navigate to selected entry point in hex view")
        self.btn_goto.clicked.connect(self._goto_selected)
        btn_layout.addWidget(self.btn_goto)

        self.btn_doc = QPushButton("View Doc")
        self.btn_doc.setToolTip("View documentation for selected entry")
        self.btn_doc.clicked.connect(self._view_doc)
        btn_layout.addWidget(self.btn_doc)

        info_layout.addLayout(btn_layout)
        layout.addWidget(info_group)

    def _populate_tree(self):
        """Populate the tree with entry points."""
        self.tree.clear()

        # Update component filter if needed
        current_filter = self.filter_combo.currentText()
        self.filter_combo.blockSignals(True)
        self.filter_combo.clear()
        self.filter_combo.addItem("All Components")
        components = sorted(set(ep.component for ep in self._entry_points))
        for comp in components:
            self.filter_combo.addItem(comp)
        # Restore previous filter if still valid
        idx = self.filter_combo.findText(current_filter)
        if idx >= 0:
            self.filter_combo.setCurrentIndex(idx)
        self.filter_combo.blockSignals(False)

        filter_component = self.filter_combo.currentText()
        search_text = self.search_box.text().lower()

        for ep in self._entry_points:
            # Apply filters
            if filter_component != "All Components" and ep.component != filter_component:
                continue
            if search_text and search_text not in ep.name.lower() and search_text not in ep.description.lower():
                continue

            item = QTreeWidgetItem([
                f"${ep.address:06X}",
                ep.name,
                ep.calling_conv
            ])
            item.setData(0, Qt.UserRole, ep)

            # Color by component
            colors = {
                "Serial": QColor(76, 175, 80),       # Green
                "SmartPort": QColor(255, 152, 0),    # Orange
                "Monitor": QColor(63, 81, 181),      # Indigo
                "ATALK": QColor(156, 39, 176),       # Purple
                "Vectors": QColor(244, 67, 54),      # Red
                "AD3.5Driver": QColor(0, 188, 212),  # Cyan
                "Diagnostics": QColor(233, 30, 99),  # Pink
                "Applesoft": QColor(139, 195, 74),   # Light Green
            }
            color = colors.get(ep.component, QColor(150, 150, 150))
            item.setForeground(1, color)

            self.tree.addTopLevelItem(item)

    def _apply_filter(self):
        """Apply current filters to the entry points tree."""
        self._populate_tree()

    def _populate_structures(self):
        """Populate the data structures tree."""
        self.ds_tree.clear()

        # Update component filter (block signals to prevent recursion)
        self.ds_filter_combo.blockSignals(True)
        current_filter = self.ds_filter_combo.currentText()
        self.ds_filter_combo.clear()
        self.ds_filter_combo.addItem("All Components")
        components = sorted(set(ds.component for ds in self._data_structures if ds.component))
        for comp in components:
            self.ds_filter_combo.addItem(comp)
        # Restore previous selection if possible
        idx = self.ds_filter_combo.findText(current_filter)
        if idx >= 0:
            self.ds_filter_combo.setCurrentIndex(idx)
        self.ds_filter_combo.blockSignals(False)

        filter_component = self.ds_filter_combo.currentText()
        search_text = self.ds_search_box.text().lower() if hasattr(self, 'ds_search_box') else ""

        for ds in self._data_structures:
            # Apply filters
            if filter_component != "All Components" and ds.component != filter_component:
                continue
            if search_text and search_text not in ds.name.lower():
                continue

            item = QTreeWidgetItem([
                f"${ds.address:06X}",
                ds.name,
                f"{ds.size}" if ds.size > 0 else "?"
            ])
            item.setData(0, Qt.UserRole, ds)

            # Color by component
            colors = {
                "Serial": QColor(76, 175, 80),
                "SmartPort": QColor(255, 152, 0),
                "Monitor": QColor(63, 81, 181),
                "AD3.5Driver": QColor(0, 188, 212),
                "Diagnostics": QColor(233, 30, 99),
                "Applesoft": QColor(139, 195, 74),
                "ATALK": QColor(156, 39, 176),
            }
            color = colors.get(ds.component, QColor(150, 150, 150))
            item.setForeground(1, color)

            self.ds_tree.addTopLevelItem(item)

    def _apply_ds_filter(self):
        """Apply current filters to the data structures tree."""
        self._populate_structures()

    def _on_ds_item_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle data structure item click - show info."""
        ds = item.data(0, Qt.UserRole)
        if ds:
            self.info_description.setText(f"{ds.name} ({ds.component})")
            self.info_doc_ref.setText(f"Address: ${ds.address:06X}, Size: {ds.size} bytes")

            # Show fields
            if ds.fields:
                fields_text = "\n".join(f"  {k}: {v}" for k, v in ds.fields.items())
                self.fields_label.setText(f"Fields:\n{fields_text}")
            else:
                self.fields_label.setText("")

    def _on_ds_item_double_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle double-click on data structure - navigate to address."""
        ds = item.data(0, Qt.UserRole)
        if ds:
            self.address_selected.emit(ds.address)

    def _on_item_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle item click - show info."""
        ep = item.data(0, Qt.UserRole)
        if ep:
            self.info_description.setText(ep.description)
            self.info_doc_ref.setText(f"Doc: {ep.doc_ref}" if ep.doc_ref else "")
            self.fields_label.setText("")  # Clear fields (only for data structures)

    def _on_item_double_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle double-click - navigate to address."""
        ep = item.data(0, Qt.UserRole)
        if ep:
            self.address_selected.emit(ep.address)

    def _goto_selected(self):
        """Navigate to selected entry point or data structure."""
        # Check which tab is active
        if self.tab_widget.currentIndex() == 0:  # Entry Points tab
            item = self.tree.currentItem()
            if item:
                ep = item.data(0, Qt.UserRole)
                if ep:
                    self.address_selected.emit(ep.address)
        else:  # Data Structures tab
            item = self.ds_tree.currentItem()
            if item:
                ds = item.data(0, Qt.UserRole)
                if ds:
                    self.address_selected.emit(ds.address)

    def _view_doc(self):
        """Request documentation view for selected entry point."""
        item = self.tree.currentItem()
        if item:
            ep = item.data(0, Qt.UserRole)
            if ep and ep.doc_ref:
                self.doc_requested.emit(ep.doc_ref)

    def set_rom(self, rom: Optional[RomFile]):
        """Set the ROM file (for validation/enhancement of entry points)."""
        self._rom = rom
        # Could validate entry points exist in ROM, show indicators

    def add_entry_point(self, ep: EntryPoint):
        """Add a custom entry point."""
        self._entry_points.append(ep)
        self._populate_tree()

    def add_data_structure(self, ds: DataStructureEntry):
        """Add a data structure entry."""
        self._data_structures.append(ds)
        self._populate_structures()

    def get_entry_point_at(self, address: int) -> Optional[EntryPoint]:
        """Get the entry point at an address, if any."""
        for ep in self._entry_points:
            if ep.address == address:
                return ep
        return None

    def get_data_structure_at(self, address: int) -> Optional[DataStructureEntry]:
        """Get data structure containing the given address, if any."""
        for ds in self._data_structures:
            if ds.address <= address < ds.address + ds.size:
                return ds
        return None

    def get_annotations(self) -> Optional[RomAnnotations]:
        """Get the loaded annotations for use by other components."""
        return self._annotations
