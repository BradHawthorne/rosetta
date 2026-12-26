"""Bank Layout Editor Widget.

Visual editor for ROM5 bank layouts with drag-and-drop component placement,
space usage visualization, and constraint validation.
"""

import logging
import json
from dataclasses import dataclass
from typing import List, Dict, Optional, Tuple
from pathlib import Path

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QScrollArea, QFrame, QSplitter, QTreeWidget, QTreeWidgetItem,
    QComboBox, QSpinBox, QGroupBox, QFormLayout, QFileDialog,
    QMessageBox, QToolBar, QMenu, QDialog, QDialogButtonBox,
    QLineEdit, QTextEdit, QCheckBox,
)
from PySide6.QtCore import Qt, Signal, QRect, QPoint, QMimeData, QSize
from PySide6.QtGui import (
    QPainter, QColor, QPen, QBrush, QFont, QDrag,
    QPaintEvent, QMouseEvent, QDragEnterEvent, QDropEvent,
)

logger = logging.getLogger(__name__)


@dataclass
class LayoutComponent:
    """A component in the bank layout."""
    name: str
    address: int
    size: int
    bank_id: int
    color: str = "#4A90D9"
    description: str = ""
    required: bool = False

    @property
    def offset(self) -> int:
        """Offset within bank."""
        return self.address & 0xFFFF

    @property
    def end_offset(self) -> int:
        """End offset within bank."""
        return self.offset + self.size


@dataclass
class LayoutBank:
    """A bank in the layout."""
    bank_id: int
    size: int = 0x10000  # 64KB default
    fill_byte: int = 0xFF
    enabled: bool = True

    @property
    def base_address(self) -> int:
        return self.bank_id << 16


class BankWidget(QFrame):
    """Visual representation of a single ROM bank."""

    component_selected = Signal(str)  # Component name
    component_moved = Signal(str, int, int)  # name, new_bank, new_offset

    HEADER_HEIGHT = 24
    MIN_HEIGHT = 100
    COMPONENT_HEIGHT = 20

    def __init__(self, bank: LayoutBank, parent=None):
        super().__init__(parent)
        self.bank = bank
        self.components: List[LayoutComponent] = []
        self.selected_component: Optional[str] = None
        self.drag_start: Optional[QPoint] = None
        self.hover_component: Optional[str] = None

        self.setFrameStyle(QFrame.Box | QFrame.Plain)
        self.setAcceptDrops(True)
        self.setMouseTracking(True)
        self.setMinimumHeight(self.MIN_HEIGHT)

    def set_components(self, components: List[LayoutComponent]):
        """Set components for this bank."""
        self.components = [c for c in components if c.bank_id == self.bank.bank_id]
        self.components.sort(key=lambda c: c.offset)
        self.update()

    def paintEvent(self, event: QPaintEvent):
        super().paintEvent(event)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)

        rect = self.rect()
        content_rect = QRect(
            rect.left() + 2,
            rect.top() + self.HEADER_HEIGHT,
            rect.width() - 4,
            rect.height() - self.HEADER_HEIGHT - 2
        )

        from romiigs.ui.themes import ThemeManager
        theme = ThemeManager.instance().colors

        # Draw header
        header_rect = QRect(rect.left(), rect.top(), rect.width(), self.HEADER_HEIGHT)
        painter.fillRect(header_rect, QColor(theme.secondary_background))

        painter.setPen(QColor(theme.foreground))
        painter.setFont(QFont("Consolas", 9, QFont.Bold))

        # Bank label
        bank_label = f"Bank ${self.bank.bank_id:02X}"
        if not self.bank.enabled:
            bank_label += " (disabled)"
        painter.drawText(header_rect.adjusted(4, 0, 0, 0), Qt.AlignVCenter, bank_label)

        # Space usage
        used = sum(c.size for c in self.components)
        pct = (used / self.bank.size) * 100 if self.bank.size > 0 else 0
        usage_text = f"{used:,} / {self.bank.size:,} ({pct:.1f}%)"
        painter.drawText(header_rect.adjusted(0, 0, -4, 0), Qt.AlignVCenter | Qt.AlignRight, usage_text)

        empty_color = QColor(theme.hover_background)

        if not self.bank.enabled:
            painter.fillRect(content_rect, QColor(theme.hover_background))
            painter.setPen(QColor(theme.muted_foreground))
            painter.drawText(content_rect, Qt.AlignCenter, "Bank Disabled")
            return

        # Draw bank background
        painter.fillRect(content_rect, QColor(theme.background))

        # Draw memory regions (empty space as dark, used as colored)
        if self.components:
            # Draw free regions
            painter.setPen(Qt.NoPen)
            painter.setBrush(empty_color)

            prev_end = 0
            for comp in self.components:
                if comp.offset > prev_end:
                    # Free region
                    self._draw_region(painter, content_rect, prev_end, comp.offset - prev_end, empty_color)
                prev_end = comp.end_offset

            # Free space at end
            if prev_end < self.bank.size:
                self._draw_region(painter, content_rect, prev_end, self.bank.size - prev_end, empty_color)

            # Draw components
            for comp in self.components:
                is_selected = comp.name == self.selected_component
                is_hover = comp.name == self.hover_component
                self._draw_component(painter, content_rect, comp, is_selected, is_hover)
        else:
            # All free
            painter.fillRect(content_rect, empty_color)
            painter.setPen(QColor(theme.muted_foreground))
            painter.drawText(content_rect, Qt.AlignCenter, "Empty Bank")

    def _draw_region(self, painter: QPainter, content_rect: QRect,
                     offset: int, size: int, color: QColor):
        """Draw a memory region."""
        if size <= 0:
            return

        x_scale = content_rect.width() / self.bank.size
        x = content_rect.left() + int(offset * x_scale)
        width = max(1, int(size * x_scale))

        painter.fillRect(x, content_rect.top(), width, content_rect.height(), color)

    def _draw_component(self, painter: QPainter, content_rect: QRect,
                        comp: LayoutComponent, selected: bool, hover: bool):
        """Draw a component block."""
        x_scale = content_rect.width() / self.bank.size
        x = content_rect.left() + int(comp.offset * x_scale)
        width = max(4, int(comp.size * x_scale))

        from romiigs.ui.themes import ThemeManager
        theme = ThemeManager.instance().colors

        # Determine colors
        base_color = QColor(comp.color)
        if selected:
            fill_color = base_color.lighter(130)
            border_color = QColor(theme.foreground)
            border_width = 2
        elif hover:
            fill_color = base_color.lighter(115)
            border_color = QColor(theme.muted_foreground)
            border_width = 1
        else:
            fill_color = base_color
            border_color = base_color.darker(120)
            border_width = 1

        # Draw block
        comp_rect = QRect(x, content_rect.top() + 2, width, content_rect.height() - 4)
        painter.fillRect(comp_rect, fill_color)
        painter.setPen(QPen(border_color, border_width))
        painter.drawRect(comp_rect)

        # Draw name if space permits — themed foreground for labels on the
        # (typically saturated) component fill, so Ctrl+T tracks it.
        if width > 40:
            painter.setPen(QColor(theme.foreground))
            painter.setFont(QFont("Consolas", 8))
            name = comp.name
            if len(name) > width // 6:
                name = name[:width // 6 - 2] + ".."
            painter.drawText(comp_rect.adjusted(2, 0, -2, 0), Qt.AlignVCenter, name)

    def _get_component_at(self, pos: QPoint) -> Optional[LayoutComponent]:
        """Get component at mouse position."""
        content_rect = QRect(
            2, self.HEADER_HEIGHT,
            self.width() - 4, self.height() - self.HEADER_HEIGHT - 2
        )

        if not content_rect.contains(pos):
            return None

        x_rel = pos.x() - content_rect.left()
        offset = int((x_rel / content_rect.width()) * self.bank.size)

        for comp in self.components:
            if comp.offset <= offset < comp.end_offset:
                return comp
        return None

    def mousePressEvent(self, event: QMouseEvent):
        if event.button() == Qt.LeftButton:
            comp = self._get_component_at(event.pos())
            if comp:
                self.selected_component = comp.name
                self.component_selected.emit(comp.name)
                self.drag_start = event.pos()
            else:
                self.selected_component = None
            self.update()

    def mouseMoveEvent(self, event: QMouseEvent):
        comp = self._get_component_at(event.pos())
        new_hover = comp.name if comp else None

        if new_hover != self.hover_component:
            self.hover_component = new_hover
            self.update()

        # Check for drag start
        if self.drag_start and self.selected_component:
            if (event.pos() - self.drag_start).manhattanLength() > 10:
                self._start_drag()

    def _start_drag(self):
        """Start drag operation for selected component."""
        if not self.selected_component:
            return

        # Find component
        comp = next((c for c in self.components if c.name == self.selected_component), None)
        if not comp:
            return

        drag = QDrag(self)
        mime_data = QMimeData()
        mime_data.setText(json.dumps({
            "name": comp.name,
            "size": comp.size,
            "source_bank": self.bank.bank_id,
            "source_offset": comp.offset,
        }))
        drag.setMimeData(mime_data)
        drag.exec_(Qt.MoveAction)
        self.drag_start = None

    def dragEnterEvent(self, event: QDragEnterEvent):
        if event.mimeData().hasText():
            try:
                data = json.loads(event.mimeData().text())
                if "name" in data and "size" in data:
                    event.acceptProposedAction()
                    return
            except json.JSONDecodeError:
                pass
        event.ignore()

    def dropEvent(self, event: QDropEvent):
        try:
            data = json.loads(event.mimeData().text())
            name = data["name"]
            size = data["size"]

            # Calculate drop offset
            content_rect = QRect(
                2, self.HEADER_HEIGHT,
                self.width() - 4, self.height() - self.HEADER_HEIGHT - 2
            )
            x_rel = event.pos().x() - content_rect.left()
            new_offset = int((x_rel / content_rect.width()) * self.bank.size)

            # Align to 256-byte boundary
            new_offset = (new_offset // 256) * 256

            # Emit move signal
            self.component_moved.emit(name, self.bank.bank_id, new_offset)
            event.acceptProposedAction()

        except (json.JSONDecodeError, KeyError) as e:
            logger.warning(f"Drop failed: {e}")
            event.ignore()


class ComponentPalette(QWidget):
    """Palette of available components for drag-and-drop."""

    component_selected = Signal(str)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.components: List[LayoutComponent] = []
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)

        # Filter
        filter_layout = QHBoxLayout()
        filter_layout.addWidget(QLabel("Filter:"))
        self.filter_edit = QLineEdit()
        self.filter_edit.setPlaceholderText("Search components...")
        self.filter_edit.textChanged.connect(self._apply_filter)
        filter_layout.addWidget(self.filter_edit)
        layout.addLayout(filter_layout)

        # Component tree
        self.tree = QTreeWidget()
        self.tree.setHeaderLabels(["Component", "Size", "Address"])
        self.tree.setDragEnabled(True)
        self.tree.itemClicked.connect(self._on_item_clicked)
        layout.addWidget(self.tree)

    def set_components(self, components: List[LayoutComponent]):
        """Set available components."""
        self.components = components
        self._populate_tree()

    def _populate_tree(self, filter_text: str = ""):
        """Populate tree with components."""
        self.tree.clear()

        # Group by bank
        by_bank: Dict[int, List[LayoutComponent]] = {}
        for comp in self.components:
            if filter_text and filter_text.lower() not in comp.name.lower():
                continue
            by_bank.setdefault(comp.bank_id, []).append(comp)

        for bank_id in sorted(by_bank.keys()):
            bank_item = QTreeWidgetItem([f"Bank ${bank_id:02X}", "", ""])
            bank_item.setFlags(bank_item.flags() & ~Qt.ItemIsDragEnabled)

            for comp in sorted(by_bank[bank_id], key=lambda c: c.offset):
                item = QTreeWidgetItem([
                    comp.name,
                    f"{comp.size:,}",
                    f"${comp.address:06X}"
                ])
                item.setData(0, Qt.UserRole, comp.name)
                item.setForeground(0, QColor(comp.color))
                bank_item.addChild(item)

            self.tree.addTopLevelItem(bank_item)
            bank_item.setExpanded(True)

        self.tree.resizeColumnToContents(0)
        self.tree.resizeColumnToContents(1)

    def _apply_filter(self, text: str):
        self._populate_tree(text)

    def _on_item_clicked(self, item: QTreeWidgetItem, column: int):
        name = item.data(0, Qt.UserRole)
        if name:
            self.component_selected.emit(name)


class ComponentPropertiesPanel(QWidget):
    """Panel for editing component properties."""

    component_changed = Signal(str)  # Component name

    def __init__(self, parent=None):
        super().__init__(parent)
        self.current_component: Optional[LayoutComponent] = None
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(4, 4, 4, 4)

        # Component info group
        info_group = QGroupBox("Component Properties")
        form = QFormLayout(info_group)

        self.name_label = QLabel("-")
        form.addRow("Name:", self.name_label)

        self.address_spin = QSpinBox()
        self.address_spin.setRange(0, 0xFFFFFF)
        self.address_spin.setDisplayIntegerBase(16)
        self.address_spin.setPrefix("$")
        self.address_spin.valueChanged.connect(self._on_address_changed)
        form.addRow("Address:", self.address_spin)

        self.size_label = QLabel("-")
        form.addRow("Size:", self.size_label)

        self.bank_combo = QComboBox()
        self.bank_combo.currentIndexChanged.connect(self._on_bank_changed)
        form.addRow("Bank:", self.bank_combo)

        self.required_check = QCheckBox()
        self.required_check.stateChanged.connect(self._on_required_changed)
        form.addRow("Required:", self.required_check)

        layout.addWidget(info_group)

        # Description
        desc_group = QGroupBox("Description")
        desc_layout = QVBoxLayout(desc_group)
        self.desc_edit = QTextEdit()
        self.desc_edit.setMaximumHeight(80)
        self.desc_edit.setReadOnly(True)
        desc_layout.addWidget(self.desc_edit)
        layout.addWidget(desc_group)

        layout.addStretch()

    def set_banks(self, banks: List[LayoutBank]):
        """Set available banks."""
        self.bank_combo.clear()
        for bank in banks:
            label = f"${bank.bank_id:02X}"
            if not bank.enabled:
                label += " (disabled)"
            self.bank_combo.addItem(label, bank.bank_id)

    def set_component(self, comp: Optional[LayoutComponent]):
        """Set component to edit."""
        self.current_component = comp

        if comp:
            self.name_label.setText(comp.name)
            self.address_spin.blockSignals(True)
            self.address_spin.setValue(comp.address)
            self.address_spin.blockSignals(False)
            self.size_label.setText(f"{comp.size:,} bytes")

            # Find bank in combo
            for i in range(self.bank_combo.count()):
                if self.bank_combo.itemData(i) == comp.bank_id:
                    self.bank_combo.blockSignals(True)
                    self.bank_combo.setCurrentIndex(i)
                    self.bank_combo.blockSignals(False)
                    break

            self.required_check.blockSignals(True)
            self.required_check.setChecked(comp.required)
            self.required_check.blockSignals(False)

            self.desc_edit.setText(comp.description or "(no description)")
        else:
            self.name_label.setText("-")
            self.size_label.setText("-")
            self.desc_edit.clear()

    def _on_address_changed(self, value: int):
        if self.current_component:
            self.current_component.address = value
            self.current_component.bank_id = (value >> 16) & 0xFF
            self.component_changed.emit(self.current_component.name)

    def _on_bank_changed(self, index: int):
        if self.current_component and index >= 0:
            new_bank = self.bank_combo.itemData(index)
            if new_bank is not None:
                old_offset = self.current_component.offset
                self.current_component.bank_id = new_bank
                self.current_component.address = (new_bank << 16) | old_offset
                self.component_changed.emit(self.current_component.name)

    def _on_required_changed(self, state: int):
        if self.current_component:
            self.current_component.required = state == Qt.Checked
            self.component_changed.emit(self.current_component.name)


class BankLayoutEditor(QWidget):
    """Visual editor for ROM5 bank layouts."""

    address_selected = Signal(int)  # Address selected for navigation
    layout_changed = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.rom = None
        self.banks: List[LayoutBank] = []
        self.components: List[LayoutComponent] = []
        self.bank_widgets: Dict[int, BankWidget] = {}

        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(4, 4, 4, 4)

        # Toolbar
        toolbar = QToolBar()

        # Template selector
        toolbar.addWidget(QLabel("Template:"))
        self.template_combo = QComboBox()
        self.template_combo.addItems(["Standard (256KB)", "Lite (128KB)", "Extended (512KB)", "Max (1MB)", "Custom"])
        self.template_combo.currentIndexChanged.connect(self._on_template_changed)
        toolbar.addWidget(self.template_combo)

        toolbar.addSeparator()

        # Actions
        validate_btn = QPushButton("Validate")
        validate_btn.setToolTip("Validate bank layout configuration")
        validate_btn.clicked.connect(self._validate_layout)
        toolbar.addWidget(validate_btn)

        export_btn = QPushButton("Export")
        export_btn.setToolTip("Export layout to JSON file")
        export_btn.clicked.connect(self._export_layout)
        toolbar.addWidget(export_btn)

        import_btn = QPushButton("Import")
        import_btn.setToolTip("Import layout from JSON file")
        import_btn.clicked.connect(self._import_layout)
        toolbar.addWidget(import_btn)

        layout.addWidget(toolbar)

        # Main splitter
        splitter = QSplitter(Qt.Horizontal)

        # Left: Component palette
        self.palette = ComponentPalette()
        self.palette.component_selected.connect(self._on_component_selected)
        splitter.addWidget(self.palette)

        # Center: Bank visualization
        banks_widget = QWidget()
        banks_layout = QVBoxLayout(banks_widget)
        banks_layout.setContentsMargins(0, 0, 0, 0)

        self.banks_scroll = QScrollArea()
        self.banks_scroll.setWidgetResizable(True)
        self.banks_scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)

        self.banks_container = QWidget()
        self.banks_vlayout = QVBoxLayout(self.banks_container)
        self.banks_vlayout.setSpacing(4)
        self.banks_scroll.setWidget(self.banks_container)

        banks_layout.addWidget(self.banks_scroll)
        splitter.addWidget(banks_widget)

        # Right: Properties panel
        self.properties = ComponentPropertiesPanel()
        self.properties.component_changed.connect(self._on_component_changed)
        splitter.addWidget(self.properties)

        splitter.setSizes([200, 500, 200])
        layout.addWidget(splitter)

        # Status bar
        self.status_label = QLabel("No ROM loaded")
        layout.addWidget(self.status_label)

        # Initialize default banks
        self._create_default_banks()

    def set_rom(self, rom):
        """Set ROM data and extract components."""
        self.rom = rom

        if rom:
            self._extract_components()
            self._update_bank_widgets()
            self.palette.set_components(self.components)
            self.properties.set_banks(self.banks)
            self._update_status()
        else:
            self.components = []
            self.palette.set_components([])
            self.status_label.setText("No ROM loaded")

    def _create_default_banks(self):
        """Create default 256KB bank layout."""
        self.banks = [
            LayoutBank(bank_id=0xFC),
            LayoutBank(bank_id=0xFD),
            LayoutBank(bank_id=0xFE),
            LayoutBank(bank_id=0xFF),
        ]
        self._update_bank_widgets()

    def _extract_components(self):
        """Extract components from ROM."""
        self.components = []

        if not self.rom:
            return

        # Colors for different component types
        colors = {
            "tool": "#4A90D9",
            "driver": "#7B68EE",
            "data": "#4CAF50",
            "code": "#FF9800",
            "unknown": "#9E9E9E",
        }

        for comp in self.rom.components:
            # Determine color based on name
            name_lower = comp.name.lower()
            if "tool" in name_lower or "manager" in name_lower:
                color = colors["tool"]
            elif "driver" in name_lower:
                color = colors["driver"]
            elif "data" in name_lower or "table" in name_lower:
                color = colors["data"]
            else:
                color = colors["code"]

            layout_comp = LayoutComponent(
                name=comp.name,
                address=comp.address,
                size=comp.size,
                bank_id=(comp.address >> 16) & 0xFF,
                color=color,
                description=comp.description,
            )
            self.components.append(layout_comp)

    def _update_bank_widgets(self):
        """Update bank visualization widgets."""
        # Clear existing
        for widget in self.bank_widgets.values():
            widget.deleteLater()
        self.bank_widgets.clear()

        # Create widgets for each bank
        for bank in self.banks:
            widget = BankWidget(bank)
            widget.set_components(self.components)
            widget.component_selected.connect(self._on_component_selected)
            widget.component_moved.connect(self._on_component_moved)

            self.banks_vlayout.addWidget(widget)
            self.bank_widgets[bank.bank_id] = widget

        self.banks_vlayout.addStretch()

    def _on_component_selected(self, name: str):
        """Handle component selection."""
        comp = next((c for c in self.components if c.name == name), None)
        self.properties.set_component(comp)

        # Update selection in all bank widgets
        for widget in self.bank_widgets.values():
            widget.selected_component = name
            widget.update()

        if comp:
            self.address_selected.emit(comp.address)

    def _on_component_moved(self, name: str, new_bank: int, new_offset: int):
        """Handle component being moved."""
        comp = next((c for c in self.components if c.name == name), None)
        if comp:
            comp.bank_id = new_bank
            comp.address = (new_bank << 16) | new_offset

            # Update all bank widgets
            for widget in self.bank_widgets.values():
                widget.set_components(self.components)

            self.properties.set_component(comp)
            self._update_status()
            self.layout_changed.emit()

    def _on_component_changed(self, name: str):
        """Handle component property change."""
        for widget in self.bank_widgets.values():
            widget.set_components(self.components)
        self._update_status()
        self.layout_changed.emit()

    def _on_template_changed(self, index: int):
        """Handle template selection."""
        templates = {
            0: [  # Standard 256KB
                LayoutBank(bank_id=0xFC),
                LayoutBank(bank_id=0xFD),
                LayoutBank(bank_id=0xFE),
                LayoutBank(bank_id=0xFF),
            ],
            1: [  # Lite 128KB
                LayoutBank(bank_id=0xFE),
                LayoutBank(bank_id=0xFF),
            ],
            2: [  # Extended 512KB
                LayoutBank(bank_id=0xF8),
                LayoutBank(bank_id=0xF9),
                LayoutBank(bank_id=0xFA),
                LayoutBank(bank_id=0xFB),
                LayoutBank(bank_id=0xFC),
                LayoutBank(bank_id=0xFD),
                LayoutBank(bank_id=0xFE),
                LayoutBank(bank_id=0xFF),
            ],
            3: [  # Max 1MB
                LayoutBank(bank_id=0xF0),
                LayoutBank(bank_id=0xF1),
                LayoutBank(bank_id=0xF2),
                LayoutBank(bank_id=0xF3),
                LayoutBank(bank_id=0xF4),
                LayoutBank(bank_id=0xF5),
                LayoutBank(bank_id=0xF6),
                LayoutBank(bank_id=0xF7),
                LayoutBank(bank_id=0xF8),
                LayoutBank(bank_id=0xF9),
                LayoutBank(bank_id=0xFA),
                LayoutBank(bank_id=0xFB),
                LayoutBank(bank_id=0xFC),
                LayoutBank(bank_id=0xFD),
                LayoutBank(bank_id=0xFE),
                LayoutBank(bank_id=0xFF),
            ],
        }

        if index in templates:
            self.banks = templates[index]
            self._update_bank_widgets()
            for widget in self.bank_widgets.values():
                widget.set_components(self.components)
            self.properties.set_banks(self.banks)
            self._update_status()
            self.layout_changed.emit()

    def _validate_layout(self):
        """Validate the current layout."""
        issues = []

        # Check for overlaps within each bank
        for bank in self.banks:
            bank_comps = [c for c in self.components if c.bank_id == bank.bank_id]
            bank_comps.sort(key=lambda c: c.offset)

            for i, c1 in enumerate(bank_comps):
                for c2 in bank_comps[i+1:]:
                    if c1.end_offset > c2.offset:
                        issues.append(
                            f"Overlap in bank ${bank.bank_id:02X}: "
                            f"{c1.name} (${c1.offset:04X}-${c1.end_offset:04X}) and "
                            f"{c2.name} (${c2.offset:04X}-${c2.end_offset:04X})"
                        )

        # Check components fit in banks
        for comp in self.components:
            bank = next((b for b in self.banks if b.bank_id == comp.bank_id), None)
            if not bank:
                issues.append(f"Component {comp.name} in unknown bank ${comp.bank_id:02X}")
            elif comp.end_offset > bank.size:
                issues.append(
                    f"Component {comp.name} extends past bank boundary "
                    f"(${comp.end_offset:04X} > ${bank.size:04X})"
                )

        # Check required components
        required = [c for c in self.components if c.required]
        valid_banks = {b.bank_id for b in self.banks if b.enabled}
        for comp in required:
            if comp.bank_id not in valid_banks:
                issues.append(f"Required component {comp.name} in disabled bank ${comp.bank_id:02X}")

        # Show results
        if issues:
            msg = "Layout Validation Issues:\n\n" + "\n".join(f"• {issue}" for issue in issues)
            QMessageBox.warning(self, "Validation Failed", msg)
        else:
            QMessageBox.information(self, "Validation Passed", "Layout is valid!")

    def _export_layout(self):
        """Export layout to JSON file."""
        path, _ = QFileDialog.getSaveFileName(
            self, "Export Layout", "", "JSON Files (*.json)"
        )
        if not path:
            return

        data = {
            "banks": [
                {
                    "bank_id": f"${b.bank_id:02X}",
                    "size": b.size,
                    "enabled": b.enabled,
                    "fill_byte": f"${b.fill_byte:02X}",
                }
                for b in self.banks
            ],
            "components": [
                {
                    "name": c.name,
                    "address": f"${c.address:06X}",
                    "size": c.size,
                    "bank_id": f"${c.bank_id:02X}",
                    "color": c.color,
                    "description": c.description,
                    "required": c.required,
                }
                for c in self.components
            ],
        }

        try:
            with open(path, 'w', encoding='utf-8') as f:
                json.dump(data, f, indent=2)
            QMessageBox.information(self, "Export Complete", f"Layout exported to {path}")
        except Exception as e:
            QMessageBox.critical(self, "Export Failed", str(e))

    def _import_layout(self):
        """Import layout from JSON file."""
        path, _ = QFileDialog.getOpenFileName(
            self, "Import Layout", "", "JSON Files (*.json)"
        )
        if not path:
            return

        try:
            with open(path, 'r', encoding='utf-8') as f:
                data = json.load(f)

            # Parse banks
            self.banks = []
            for b in data.get("banks", []):
                bank_id = int(b["bank_id"].replace("$", ""), 16) if isinstance(b["bank_id"], str) else b["bank_id"]
                fill = int(b.get("fill_byte", "0xFF").replace("$", ""), 16) if isinstance(b.get("fill_byte"), str) else b.get("fill_byte", 0xFF)
                self.banks.append(LayoutBank(
                    bank_id=bank_id,
                    size=b.get("size", 0x10000),
                    enabled=b.get("enabled", True),
                    fill_byte=fill,
                ))

            # Parse components
            self.components = []
            for c in data.get("components", []):
                addr = int(c["address"].replace("$", ""), 16) if isinstance(c["address"], str) else c["address"]
                bank = int(c["bank_id"].replace("$", ""), 16) if isinstance(c["bank_id"], str) else c["bank_id"]
                self.components.append(LayoutComponent(
                    name=c["name"],
                    address=addr,
                    size=c["size"],
                    bank_id=bank,
                    color=c.get("color", "#4A90D9"),
                    description=c.get("description", ""),
                    required=c.get("required", False),
                ))

            self._update_bank_widgets()
            for widget in self.bank_widgets.values():
                widget.set_components(self.components)
            self.palette.set_components(self.components)
            self.properties.set_banks(self.banks)
            self._update_status()
            self.layout_changed.emit()

            QMessageBox.information(self, "Import Complete", f"Layout imported from {path}")

        except Exception as e:
            QMessageBox.critical(self, "Import Failed", str(e))

    def _update_status(self):
        """Update status bar."""
        total_size = sum(b.size for b in self.banks if b.enabled)
        used_size = sum(c.size for c in self.components)
        pct = (used_size / total_size * 100) if total_size > 0 else 0

        self.status_label.setText(
            f"{len(self.banks)} banks ({total_size // 1024}KB) | "
            f"{len(self.components)} components | "
            f"Space used: {used_size:,} / {total_size:,} bytes ({pct:.1f}%)"
        )
