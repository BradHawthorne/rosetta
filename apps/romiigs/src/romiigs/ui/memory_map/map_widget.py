"""Interactive memory map visualization widget."""

from typing import Optional
from PySide6.QtWidgets import (
    QGraphicsView, QGraphicsScene, QGraphicsRectItem,
    QGraphicsTextItem, QGraphicsItem, QToolTip, QWidget
)
from PySide6.QtCore import Qt, Signal, QRectF, QPointF
from PySide6.QtGui import (
    QColor, QPen, QBrush, QFont, QPainter,
    QWheelEvent, QMouseEvent, QResizeEvent
)

from ...core.rom_file import RomFile, BankId, BANK_SIZE
from ...core.component import Component, KNOWN_COMPONENTS
from ...core.rom_definitions import RomDefinitionLoader, ComponentDef, BankDefinition
from ...core.region_map import RegionMap, RegionType
from ..widgets.region_legend import REGION_COLORS


class ComponentRectItem(QGraphicsRectItem):
    """A clickable rectangle representing a ROM component."""

    def __init__(self, component: Component, rect: QRectF, parent=None):
        super().__init__(rect, parent)
        self.component = component
        self._color = QColor(self.component.color)
        self._setup_appearance()

    def _setup_appearance(self):
        """Configure the visual appearance."""
        self.setBrush(QBrush(self._color))
        self.setPen(QPen(self._color.darker(150), 1))
        self.setAcceptHoverEvents(True)
        self.setFlag(QGraphicsItem.ItemIsSelectable)

    def hoverEnterEvent(self, event):
        """Highlight on hover."""
        self.setBrush(QBrush(self._color.lighter(130)))
        self.setCursor(Qt.PointingHandCursor)
        super().hoverEnterEvent(event)

    def hoverLeaveEvent(self, event):
        """Restore normal appearance."""
        self.setBrush(QBrush(self._color))
        self.setCursor(Qt.ArrowCursor)
        super().hoverLeaveEvent(event)


class ToolboxComponentRectItem(QGraphicsRectItem):
    """A clickable rectangle representing a toolbox component (from ROM definitions)."""

    def __init__(self, component: ComponentDef, bank_id: str, rect: QRectF, parent=None):
        super().__init__(rect, parent)
        self.component = component
        self.bank_id = bank_id
        self._color = QColor(self.component.color)
        self._setup_appearance()

    def _setup_appearance(self):
        """Configure the visual appearance."""
        self.setBrush(QBrush(self._color))
        self.setPen(QPen(self._color.darker(150), 1))
        self.setAcceptHoverEvents(True)
        self.setFlag(QGraphicsItem.ItemIsSelectable)

    def hoverEnterEvent(self, event):
        """Highlight on hover."""
        self.setBrush(QBrush(self._color.lighter(130)))
        self.setCursor(Qt.PointingHandCursor)
        super().hoverEnterEvent(event)

    def hoverLeaveEvent(self, event):
        """Restore normal appearance."""
        self.setBrush(QBrush(self._color))
        self.setCursor(Qt.ArrowCursor)
        super().hoverLeaveEvent(event)


class MemoryMapWidget(QGraphicsView):
    """
    Interactive memory map visualization.

    Features:
    - Visual representation of ROM banks and components
    - Color-coded regions by component type
    - Zoom and pan support
    - Click-to-navigate to address
    - Hover tooltips with component info
    - Auto-scales to fill available space
    """

    address_clicked = Signal(int)  # Emitted when user clicks an address
    component_selected = Signal(object)  # Emitted when component is selected

    # Layout constants (these are now minimum/base values)
    MIN_BANK_HEIGHT = 20
    BANK_MARGIN = 4
    LABEL_WIDTH = 60

    def __init__(self, parent=None):
        super().__init__(parent)

        self._rom: Optional[RomFile] = None
        self._rom_id: Optional[str] = None  # ROM ID for loading correct bank definitions
        self._component_items: list[ComponentRectItem] = []
        self._toolbox_items: list[ToolboxComponentRectItem] = []
        self._region_overlay_items: list[QGraphicsRectItem] = []
        self._region_map: Optional[RegionMap] = None
        self._show_region_overlay: bool = False
        self._zoom_level: float = 1.0
        self._needs_rebuild: bool = False

        # Cached dimensions (calculated on resize)
        self._bank_width: float = 400
        self._bank_height: float = 20

        # ROM definitions loader for multi-bank components
        self._def_loader = RomDefinitionLoader()
        self._bank_definitions: dict[str, BankDefinition] = {}

        # Setup scene
        self._scene = QGraphicsScene(self)
        self.setScene(self._scene)

        # Configure view for auto-scaling
        self.setRenderHint(QPainter.Antialiasing)
        self.setRenderHint(QPainter.TextAntialiasing)
        self.setDragMode(QGraphicsView.NoDrag)  # No drag - we auto-fit
        self.setTransformationAnchor(QGraphicsView.AnchorViewCenter)
        self.setResizeAnchor(QGraphicsView.AnchorViewCenter)
        self.setVerticalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
        self.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
        self.setBackgroundBrush(QBrush(QColor(25, 25, 25)))

        # Ensure widget expands to fill space
        from PySide6.QtWidgets import QSizePolicy
        self.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)

        # Font for labels (will be scaled)
        self._label_font = QFont("Consolas", 7)
        self._header_font = QFont("Consolas", 8, QFont.Bold)

    def set_rom(self, rom: RomFile):
        """Set the ROM to visualize."""
        self._rom = rom
        self._rom_id = self._get_rom_id_for_definitions(rom)
        self._rebuild_view()

    def _get_rom_id_for_definitions(self, rom: RomFile) -> Optional[str]:
        """Convert RomFile.rom_type to ROM ID string for bank definitions.

        Maps RomType enum values to the rom_id strings used in bank definition
        JSON files (e.g., RomType.ROM04 -> "rom04").
        """
        from ...core.rom_file import RomType

        rom_id_map = {
            RomType.ROM01: "rom01",
            RomType.ROM03: "rom03",
            RomType.ROM04: "rom04",
            # ROM04 Prototype 12 folds to the base rom04 banks: its toolbox
            # banks ($FC/$FD/$FE -- the only ones the map draws) are byte-
            # identical to Mark Twain; only bank $FF and the serial entry differ.
            RomType.ROM04_PROTO: "rom04",
            RomType.ROM05: "rom05",
            # ROM5 Lite/Extended/Max are PACKER-GENERATED layouts, not shipped
            # ROMs -- there are (intentionally) no static bank-definition JSONs
            # for them, so this is not a coverage gap.  Fold them to the "rom05"
            # base id; load_bank() then returns None for each bank (no static
            # def) rather than borrowing an unrelated ROM3/4 bank.
            RomType.ROM05_LITE: "rom05",
            RomType.ROM05_EXTENDED: "rom05",
            RomType.ROM05_MAX: "rom05",
        }
        return rom_id_map.get(rom.rom_type)

    def set_region_map(self, region_map: Optional[RegionMap]):
        """Set the region map and add a region-type colour overlay."""
        self._region_map = region_map
        if self._show_region_overlay and region_map:
            self._draw_region_overlay()

    def toggle_region_overlay(self) -> bool:
        """Toggle the region overlay on/off.  Returns new state."""
        self._show_region_overlay = not self._show_region_overlay
        if self._show_region_overlay and self._region_map:
            self._draw_region_overlay()
        else:
            self._remove_region_overlay()
        return self._show_region_overlay

    def _calculate_dimensions(self):
        """Calculate bank dimensions based on current widget size."""
        # Get available space
        view_width = self.viewport().width()
        view_height = self.viewport().height()

        # Calculate bank width (fill horizontal space minus label and margins)
        self._bank_width = max(200, view_width - self.LABEL_WIDTH - self.BANK_MARGIN * 2)

        # Count visible banks
        num_banks = 4  # FC, FD, FE, FF
        if self._rom:
            num_banks = len([b for b in [BankId.FC, BankId.FD, BankId.FE, BankId.FF]
                           if b in self._rom.banks])
        num_banks = max(1, num_banks)

        # Calculate bank height to fill vertical space
        total_margins = self.BANK_MARGIN * (num_banks + 1)
        available_height = view_height - total_margins
        self._bank_height = max(self.MIN_BANK_HEIGHT, available_height / num_banks)

    def _rebuild_view(self):
        """Rebuild the entire memory map visualization."""
        self._scene.clear()
        self._component_items.clear()
        self._toolbox_items.clear()
        self._needs_rebuild = False

        if not self._rom:
            return

        # Calculate dimensions based on current widget size
        self._calculate_dimensions()

        # Load bank definitions for toolbox components
        # Pass ROM ID to get version-specific definitions (e.g., rom04_bank_fe.json)
        self._bank_definitions = {}
        for bank_id_str in ["FC", "FD", "FE"]:
            bank_def = self._def_loader.load_bank(bank_id_str, self._rom_id)
            if bank_def:
                self._bank_definitions[bank_id_str] = bank_def

        y_offset = self.BANK_MARGIN

        # Draw each bank
        bank_order = [BankId.FC, BankId.FD, BankId.FE, BankId.FF]
        for bank_id in bank_order:
            if bank_id in self._rom.banks:
                self._draw_bank(bank_id, y_offset)
                y_offset += self._bank_height + self.BANK_MARGIN

        # Set scene rect to exactly match the content
        self._scene.setSceneRect(0, 0,
                                  self.LABEL_WIDTH + self._bank_width + self.BANK_MARGIN,
                                  y_offset)

        # Fit view to scene (no zoom, just fit)
        self.fitInView(self._scene.sceneRect(), Qt.IgnoreAspectRatio)

    def _draw_bank(self, bank_id: BankId, y_offset: float):
        """Draw a single bank with its components."""
        x_offset = self.LABEL_WIDTH
        bank_id_str = f"{bank_id.value:02X}"

        # Bank label (compact for small heights)
        label_text = f"${bank_id_str}" if self._bank_height < 40 else f"${bank_id_str}0000"
        label = self._scene.addText(label_text, self._header_font)
        label.setDefaultTextColor(QColor(150, 200, 150))
        label.setPos(2, y_offset + self._bank_height / 2 - 8)

        # Bank background
        bank_rect = self._scene.addRect(
            x_offset, y_offset,
            self._bank_width, self._bank_height,
            QPen(QColor(60, 60, 60), 1),
            QBrush(QColor(40, 40, 40))
        )

        # Draw components for Bank $FF (firmware)
        if bank_id == BankId.FF:
            self._draw_components(x_offset, y_offset)
        # Draw toolbox components for Banks $FC, $FD, $FE
        elif bank_id_str in self._bank_definitions:
            self._draw_toolbox_components(bank_id_str, x_offset, y_offset)
        else:
            # Fallback: Draw simple usage bar
            self._draw_bank_usage(bank_id, x_offset, y_offset)

        # Address markers at bottom (only if tall enough)
        if self._bank_height >= 40:
            self._draw_address_markers(bank_id, x_offset, y_offset)

    def _draw_components(self, x_offset: float, y_offset: float):
        """Draw component regions for Bank $FF."""
        scale = self._bank_width / BANK_SIZE
        comp_height = max(8, self._bank_height - 6)  # Leave small margin

        for comp in KNOWN_COMPONENTS:
            # Calculate position
            comp_x = x_offset + comp.offset * scale
            comp_width = comp.size * scale

            # Skip if too small to see
            if comp_width < 2:
                comp_width = 2

            rect = QRectF(comp_x, y_offset + 2, comp_width, comp_height)
            item = ComponentRectItem(comp, rect)
            self._scene.addItem(item)
            self._component_items.append(item)

            # Add label if wide enough and tall enough
            if comp_width > 30 and self._bank_height >= 25:
                label = self._scene.addText(comp.name, self._label_font)
                label.setDefaultTextColor(QColor(255, 255, 255))
                # Center the label
                label_width = label.boundingRect().width()
                if label_width < comp_width - 4:
                    label.setPos(comp_x + (comp_width - label_width) / 2, y_offset + 4)
                else:
                    label.setPos(comp_x + 2, y_offset + 4)

    def _draw_toolbox_components(self, bank_id_str: str, x_offset: float, y_offset: float):
        """Draw toolbox component regions for a bank using ROM definitions."""
        bank_def = self._bank_definitions.get(bank_id_str)
        if not bank_def:
            return

        scale = self._bank_width / BANK_SIZE
        bank_base = bank_def.address
        comp_height = max(8, self._bank_height - 6)

        for comp in bank_def.components:
            # Calculate position within bank
            comp_offset = comp.address - bank_base
            comp_x = x_offset + comp_offset * scale
            comp_width = comp.size * scale

            # Minimum visible width
            if comp_width < 2:
                comp_width = 2

            rect = QRectF(comp_x, y_offset + 2, comp_width, comp_height)
            item = ToolboxComponentRectItem(comp, bank_id_str, rect)
            self._scene.addItem(item)
            self._toolbox_items.append(item)

            # Add label if wide enough and tall enough
            if comp_width > 30 and self._bank_height >= 25:
                # Use short name for narrow components
                display_name = comp.name
                if comp_width < 60 and len(comp.name) > 8:
                    display_name = comp.name[:6] + ".."
                elif comp_width < 80 and len(comp.name) > 10:
                    display_name = comp.name[:8] + ".."

                label = self._scene.addText(display_name, self._label_font)
                label.setDefaultTextColor(QColor(255, 255, 255))
                label_width = label.boundingRect().width()
                if label_width < comp_width - 4:
                    label.setPos(comp_x + (comp_width - label_width) / 2, y_offset + 4)
                else:
                    label.setPos(comp_x + 2, y_offset + 4)

    def _draw_bank_usage(self, bank_id: BankId, x_offset: float, y_offset: float):
        """Draw a simple usage indicator for non-FF banks (fallback)."""
        bank = self._rom.banks.get(bank_id)
        if not bank:
            return

        # Count non-zero bytes as a rough usage metric
        non_zero = sum(1 for b in bank.data if b != 0x00 and b != 0xFF)
        usage = non_zero / BANK_SIZE

        # Draw usage bar
        bar_width = self._bank_width * usage
        bar_height = max(8, self._bank_height - 6)
        color = QColor(80, 120, 180)  # Blue for toolbox banks

        self._scene.addRect(
            x_offset, y_offset + 2,
            bar_width, bar_height,
            QPen(color.darker(150), 1),
            QBrush(color)
        )

        # Bank description (only if tall enough)
        if self._bank_height >= 30:
            descriptions = {
                BankId.FC: "Toolbox Dispatch",
                BankId.FD: "Toolbox Code",
                BankId.FE: "Toolbox Entry",
            }
            if bank_id in descriptions:
                label = self._scene.addText(descriptions[bank_id], self._label_font)
                label.setDefaultTextColor(QColor(200, 200, 200))
                label.setPos(x_offset + 5, y_offset + 4)

            # Usage percentage
            pct_label = self._scene.addText(f"{usage*100:.0f}%", self._label_font)
            pct_label.setDefaultTextColor(QColor(180, 180, 180))
            pct_label.setPos(x_offset + self._bank_width - 30, y_offset + 4)

    def _draw_address_markers(self, bank_id: BankId, x_offset: float, y_offset: float):
        """Draw address markers below the bank."""
        scale = self._bank_width / BANK_SIZE
        base_addr = bank_id.value << 16

        # Adjust interval based on available width
        if self._bank_width < 300:
            marker_interval = 0x8000  # 32KB intervals for narrow view
        else:
            marker_interval = 0x4000  # 16KB intervals

        for offset in range(0, BANK_SIZE + 1, marker_interval):
            x = x_offset + offset * scale
            addr = base_addr + offset

            # Tick mark
            tick_bottom = y_offset + self._bank_height - 2
            tick_top = tick_bottom - 4
            self._scene.addLine(
                x, tick_top,
                x, tick_bottom,
                QPen(QColor(100, 100, 100))
            )

    def wheelEvent(self, event: QWheelEvent):
        """Handle mouse wheel for zooming."""
        if event.modifiers() & Qt.ControlModifier:
            # Zoom
            factor = 1.15 if event.angleDelta().y() > 0 else 1 / 1.15
            self._zoom_level *= factor

            # Limit zoom range
            if 0.25 <= self._zoom_level <= 4.0:
                self.scale(factor, factor)
            else:
                self._zoom_level /= factor  # Revert
            event.accept()
        else:
            super().wheelEvent(event)

    def mousePressEvent(self, event: QMouseEvent):
        """Handle mouse clicks on components."""
        if event.button() == Qt.LeftButton:
            item = self.itemAt(event.pos())
            if isinstance(item, ComponentRectItem):
                self.component_selected.emit(item.component)
                # Calculate address at click position
                scene_pos = self.mapToScene(event.pos())
                self._emit_address_at(scene_pos)
            elif isinstance(item, ToolboxComponentRectItem):
                # Emit toolbox component as well
                self.component_selected.emit(item.component)
                # Navigate to the component's address
                self.address_clicked.emit(item.component.address)
        super().mousePressEvent(event)

    def _emit_address_at(self, scene_pos: QPointF):
        """Calculate and emit the address at a scene position."""
        if not self._rom:
            return

        # Determine which bank row we're in
        y = scene_pos.y()
        bank_idx = int((y - self.BANK_MARGIN) / (self._bank_height + self.BANK_MARGIN))

        bank_order = [BankId.FC, BankId.FD, BankId.FE, BankId.FF]
        if 0 <= bank_idx < len(bank_order):
            bank_id = bank_order[bank_idx]
            if bank_id in self._rom.banks:
                # Calculate offset within bank
                x = scene_pos.x() - self.LABEL_WIDTH
                if 0 <= x <= self._bank_width:
                    offset = int(x / self._bank_width * BANK_SIZE)
                    address = (bank_id.value << 16) | offset
                    self.address_clicked.emit(address)

    def mouseMoveEvent(self, event: QMouseEvent):
        """Show tooltip with component info on hover."""
        item = self.itemAt(event.pos())
        if isinstance(item, ComponentRectItem):
            comp = item.component
            tooltip = (
                f"<b>{comp.name}</b><br>"
                f"Address: ${comp.address:06X}<br>"
                f"Size: ${comp.size:04X} ({comp.size:,} bytes)<br>"
                f"{comp.description}"
            )
            QToolTip.showText(event.globalPosition().toPoint(), tooltip, self)
        elif isinstance(item, ToolboxComponentRectItem):
            comp = item.component
            tool_info = ""
            if comp.tool_number is not None:
                tool_info = f"<br>Tool Number: ${comp.tool_number:02X}"
            func_info = ""
            if comp.functions:
                func_info = f"<br>Functions: {len(comp.functions)}"
            tooltip = (
                f"<b>{comp.name}</b>{tool_info}<br>"
                f"Address: ${comp.address:06X}<br>"
                f"Size: ${comp.size:04X} ({comp.size:,} bytes){func_info}<br>"
                f"{comp.description}"
            )
            QToolTip.showText(event.globalPosition().toPoint(), tooltip, self)
        else:
            QToolTip.hideText()
        super().mouseMoveEvent(event)

    def resizeEvent(self, event: QResizeEvent):
        """Handle resize - rebuild to fill new size."""
        super().resizeEvent(event)
        # Rebuild view to match new size
        if self._rom:
            self._rebuild_view()

    def showEvent(self, event):
        """Handle show - rebuild on first display."""
        super().showEvent(event)
        if self._rom and not self._scene.items():
            self._rebuild_view()

    def zoom_to_fit(self):
        """Zoom to fit all content."""
        self.fitInView(self._scene.sceneRect(), Qt.IgnoreAspectRatio)
        self._zoom_level = 1.0

    # ------------------------------------------------------------------
    # Region overlay helpers
    # ------------------------------------------------------------------

    def _draw_region_overlay(self) -> None:
        """Draw semi-transparent region-type coloured rectangles."""
        self._remove_region_overlay()

        if not self._rom or not self._region_map:
            return

        bank_order = [BankId.FC, BankId.FD, BankId.FE, BankId.FF]
        scale = self._bank_width / BANK_SIZE
        overlay_height = max(6, self._bank_height - 4)

        for idx, bank_id in enumerate(bank_order):
            if bank_id not in self._rom.banks:
                continue

            y_base = self.BANK_MARGIN + idx * (self._bank_height + self.BANK_MARGIN)
            x_base = self.LABEL_WIDTH
            bank_addr = bank_id.value << 16

            regions = self._region_map.get_regions_in_range(
                bank_addr, bank_addr + BANK_SIZE
            )
            for region in regions:
                r_start = max(region.start, bank_addr) - bank_addr
                r_end = min(region.end, bank_addr + BANK_SIZE) - bank_addr

                rx = x_base + r_start * scale
                rw = (r_end - r_start) * scale
                if rw < 1:
                    rw = 1

                color = REGION_COLORS.get(
                    region.region_type, QColor(50, 50, 50)
                )
                color.setAlpha(100)  # semi-transparent

                rect_item = self._scene.addRect(
                    rx, y_base + 2, rw, overlay_height,
                    QPen(color.darker(130), 0),
                    QBrush(color),
                )
                rect_item.setZValue(10)  # above bank background, below labels
                self._region_overlay_items.append(rect_item)

    def _remove_region_overlay(self) -> None:
        """Remove all region overlay rectangles."""
        for item in self._region_overlay_items:
            self._scene.removeItem(item)
        self._region_overlay_items.clear()

    def highlight_address(self, address: int):
        """Highlight the region containing an address."""
        # Clear previous selection
        for item in self._component_items:
            item.setSelected(False)
        for item in self._toolbox_items:
            item.setSelected(False)

        # Check Bank $FF firmware components
        if 0xFF0000 <= address <= 0xFFFFFF:
            offset = address - 0xFF0000
            for item in self._component_items:
                if item.component.contains_offset(offset):
                    item.setSelected(True)
                    self.centerOn(item)
                    return

        # Check toolbox components in banks $FC, $FD, $FE
        for item in self._toolbox_items:
            comp = item.component
            if comp.contains_address(address):
                item.setSelected(True)
                self.centerOn(item)
                return
