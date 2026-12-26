"""Tool Dependency Graph widget for visualizing toolbox relationships.

Displays Apple IIGS toolbox tool dependencies as an interactive graph,
showing which tools depend on which others and the proper startup ordering.

Uses centralized toolbox_reference module for tool data.
"""

from typing import Optional
from dataclasses import dataclass, field
from PySide6.QtWidgets import (
    QGraphicsView, QGraphicsScene, QGraphicsEllipseItem,
    QGraphicsTextItem, QGraphicsLineItem, QGraphicsItem,
    QToolTip, QWidget, QVBoxLayout, QHBoxLayout, QLabel,
    QComboBox, QCheckBox, QGroupBox, QMenu, QApplication
)
from PySide6.QtGui import QAction
from PySide6.QtCore import Qt, Signal, QRectF, QPointF, QLineF
from PySide6.QtGui import (
    QColor, QPen, QBrush, QFont, QPainter,
    QWheelEvent, QMouseEvent, QPainterPath, QPolygonF
)
import math

from ...core.rom_definitions import RomDefinitionLoader, ComponentDef
from ...core.toolbox_reference import (
    TOOL_NAMES, TOOL_BANKS, TOOL_DEPENDENCIES, TOOL_EXTENSIONS,
    get_tool, tool_in_bank,
)
from romiigs.ui.themes import ThemeAwareMixin, ThemeColors


@dataclass
class ToolNode:
    """Represents a tool in the dependency graph."""
    tool_number: int
    name: str
    bank: str  # Primary bank
    dependencies: list[int] = field(default_factory=list)
    dependents: list[int] = field(default_factory=list)
    startup_order: int = 0
    x: float = 0.0
    y: float = 0.0
    extension_banks: list[str] = field(default_factory=list)  # Additional banks with extension code

    @property
    def all_banks(self) -> list[str]:
        """Get all banks this tool has code in (primary + extensions)."""
        banks = [self.bank]
        banks.extend(self.extension_banks)
        return banks

    @property
    def has_cross_bank_code(self) -> bool:
        """True if this tool has code spanning multiple banks."""
        return len(self.extension_banks) > 0


# Tool data is now imported from toolbox_reference module
# TOOL_DEPENDENCIES, TOOL_NAMES, TOOL_BANKS, tool_in_bank are all imported

# Bank colors
BANK_COLORS = {
    "FC": QColor(233, 30, 99),   # Pink - System Managers
    "FD": QColor(63, 81, 181),   # Indigo - UI Managers
    "FE": QColor(76, 175, 80),   # Green - Toolbox Core
    "FF": QColor(255, 152, 0),   # Orange - Firmware
}


class ToolNodeItem(QGraphicsEllipseItem):
    """A clickable ellipse representing a tool node."""

    def __init__(self, node: ToolNode, rect: QRectF, filter_bank: str = None, parent=None):
        super().__init__(rect, parent)
        self.node = node
        self._filter_bank = filter_bank
        self._color = BANK_COLORS.get(node.bank, QColor(150, 150, 150))
        # Check if this is an "extension view" - tool's primary bank differs from filter
        self._is_extension_view = (
            filter_bank is not None and
            node.bank != filter_bank and
            filter_bank in node.extension_banks
        )
        self._setup_appearance()

    def _setup_appearance(self):
        """Configure the visual appearance."""
        if self._is_extension_view:
            # Extension view: use a lighter/faded version to show it's not primary
            faded = QColor(self._color)
            faded.setAlpha(140)
            self.setBrush(QBrush(faded))
            # Double border to indicate cross-bank
            pen = QPen(self._color, 3)
            pen.setStyle(Qt.DotLine)
        else:
            self.setBrush(QBrush(self._color))
            # Cross-bank tools get a dashed border to indicate they span banks
            pen = QPen(self._color.darker(150), 3 if self.node.has_cross_bank_code else 2)
            if self.node.has_cross_bank_code:
                pen.setStyle(Qt.DashLine)
        self.setPen(pen)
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


class DependencyArrow(QGraphicsLineItem):
    """An arrow showing dependency between tools."""

    def __init__(self, start: QPointF, end: QPointF, parent=None):
        super().__init__(QLineF(start, end), parent)
        self.setPen(QPen(QColor(100, 100, 100), 1.5))
        self._arrow_size = 8

    def paint(self, painter, option, widget):
        """Paint the line with an arrowhead."""
        super().paint(painter, option, widget)

        line = self.line()
        if line.length() < 1:
            return

        # Calculate arrow head
        angle = math.atan2(-line.dy(), line.dx())
        arrow_p1 = line.p2() - QPointF(
            math.cos(angle - math.pi / 6) * self._arrow_size,
            -math.sin(angle - math.pi / 6) * self._arrow_size
        )
        arrow_p2 = line.p2() - QPointF(
            math.cos(angle + math.pi / 6) * self._arrow_size,
            -math.sin(angle + math.pi / 6) * self._arrow_size
        )

        # Draw arrowhead
        painter.setPen(self.pen())
        painter.setBrush(QBrush(self.pen().color()))
        arrow_head = QPolygonF([line.p2(), arrow_p1, arrow_p2])
        painter.drawPolygon(arrow_head)


class DependencyGraphWidget(ThemeAwareMixin, QWidget):
    """
    Widget for visualizing Apple IIGS Toolbox tool dependencies.

    Features:
    - Hierarchical layout showing dependency tree
    - Color-coded by ROM bank
    - Interactive nodes with details on click
    - Filter by bank or show all
    - Startup order display
    """

    tool_selected = Signal(int, str)  # Emitted with tool number and name

    # Layout constants
    NODE_RADIUS = 30
    LEVEL_HEIGHT = 100
    NODE_SPACING = 90

    def __init__(self, parent=None):
        super().__init__(parent)
        self._nodes: dict[int, ToolNode] = {}
        self._node_items: dict[int, ToolNodeItem] = {}
        self._setup_ui()
        self._build_graph()
        self._layout_nodes()
        self._draw_graph()
        self._subscribe_theme()

    def _apply_theme(self, colors: ThemeColors) -> None:
        """Restyle legend and details labels."""
        muted = f"color: {colors.muted_foreground};"
        for name in ("_cross_label", "_ext_label", "_asterisk_label", "details_label"):
            label = getattr(self, name, None)
            if label is not None:
                label.setStyleSheet(muted)

    def _setup_ui(self):
        """Set up the widget UI."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(5, 5, 5, 5)
        layout.setSpacing(5)

        # Header
        header = QLabel("Tool Dependency Graph")
        header.setFont(QFont("Segoe UI", 10, QFont.Bold))
        layout.addWidget(header)

        # Filter controls
        filter_layout = QHBoxLayout()

        self.bank_filter = QComboBox()
        self.bank_filter.addItems(["All Banks", "Bank $FC", "Bank $FD", "Bank $FE"])
        self.bank_filter.currentTextChanged.connect(self._on_filter_changed)
        filter_layout.addWidget(QLabel("Filter:"))
        filter_layout.addWidget(self.bank_filter)

        self.show_labels = QCheckBox("Show Labels")
        self.show_labels.setChecked(True)
        self.show_labels.stateChanged.connect(self._on_filter_changed)
        filter_layout.addWidget(self.show_labels)

        self.show_extensions = QCheckBox("Include Extensions")
        self.show_extensions.setChecked(True)
        self.show_extensions.setToolTip(
            "When filtering by bank, also show tools that have extension code in that bank"
        )
        self.show_extensions.stateChanged.connect(self._on_filter_changed)
        filter_layout.addWidget(self.show_extensions)

        filter_layout.addStretch()
        layout.addLayout(filter_layout)

        # Graphics view
        self._scene = QGraphicsScene(self)
        self._view = QGraphicsView(self._scene)
        self._view.setRenderHint(QPainter.Antialiasing)
        self._view.setRenderHint(QPainter.TextAntialiasing)
        self._view.setDragMode(QGraphicsView.ScrollHandDrag)
        self._view.setTransformationAnchor(QGraphicsView.AnchorUnderMouse)
        self._view.setBackgroundBrush(QBrush(QColor(30, 30, 30)))
        self._view.wheelEvent = self._wheel_event
        self._view.setContextMenuPolicy(Qt.CustomContextMenu)
        self._view.customContextMenuRequested.connect(self._show_context_menu)
        layout.addWidget(self._view)

        # Legend
        legend = QGroupBox("Legend")
        legend_layout = QHBoxLayout(legend)
        for bank, color in BANK_COLORS.items():
            if bank != "FF":
                label = QLabel(f"Bank ${bank}")
                label.setStyleSheet(f"color: {color.name()}; font-weight: bold;")
                legend_layout.addWidget(label)
        # Cross-bank indicators
        legend_layout.addSpacing(20)
        self._cross_label = QLabel("--- = Cross-bank")
        self._cross_label.setToolTip("Dashed border: tool has code in multiple banks")
        legend_layout.addWidget(self._cross_label)

        self._ext_label = QLabel("··· = Extension")
        self._ext_label.setToolTip("Dotted + faded: viewing extension code, main tool is in another bank")
        legend_layout.addWidget(self._ext_label)

        self._asterisk_label = QLabel("* = Ext. view")
        self._asterisk_label.setToolTip("Asterisk in label: tool's main code is in a different bank")
        legend_layout.addWidget(self._asterisk_label)

        legend_layout.addStretch()
        layout.addWidget(legend)

        # Details panel
        self.details_label = QLabel("Click a node for details")
        layout.addWidget(self.details_label)

    def _build_graph(self):
        """Build the dependency graph data structure."""
        self._nodes.clear()

        # Create nodes
        for tool_num, deps in TOOL_DEPENDENCIES.items():
            name = TOOL_NAMES.get(tool_num, f"Tool ${tool_num:02X}")
            bank = TOOL_BANKS.get(tool_num, "??")
            ext_banks = TOOL_EXTENSIONS.get(tool_num, [])
            node = ToolNode(
                tool_number=tool_num,
                name=name,
                bank=bank,
                dependencies=list(deps),
                extension_banks=list(ext_banks)
            )
            self._nodes[tool_num] = node

        # Build reverse dependencies (dependents)
        for tool_num, node in self._nodes.items():
            for dep in node.dependencies:
                if dep in self._nodes:
                    self._nodes[dep].dependents.append(tool_num)

        # Calculate startup order using topological sort
        self._calculate_startup_order()

    def _calculate_startup_order(self):
        """Calculate startup order using topological sort."""
        visited = set()
        order = []

        def visit(tool_num):
            if tool_num in visited:
                return
            visited.add(tool_num)
            node = self._nodes.get(tool_num)
            if node:
                for dep in node.dependencies:
                    visit(dep)
                order.append(tool_num)

        for tool_num in self._nodes:
            visit(tool_num)

        for i, tool_num in enumerate(order):
            if tool_num in self._nodes:
                self._nodes[tool_num].startup_order = i + 1

    def _layout_nodes(self):
        """Calculate node positions using hierarchical layout."""
        # Group by dependency depth
        levels: dict[int, list[int]] = {}

        def get_depth(tool_num, visited=None):
            if visited is None:
                visited = set()
            if tool_num in visited:
                return 0
            visited.add(tool_num)
            node = self._nodes.get(tool_num)
            if not node or not node.dependencies:
                return 0
            return 1 + max(get_depth(d, visited.copy()) for d in node.dependencies)

        for tool_num in self._nodes:
            depth = get_depth(tool_num)
            if depth not in levels:
                levels[depth] = []
            levels[depth].append(tool_num)

        # Position nodes
        for level, tools in levels.items():
            y = level * self.LEVEL_HEIGHT
            total_width = len(tools) * self.NODE_SPACING
            start_x = -total_width / 2

            for i, tool_num in enumerate(tools):
                x = start_x + i * self.NODE_SPACING + self.NODE_SPACING / 2
                self._nodes[tool_num].x = x
                self._nodes[tool_num].y = y

    def _tool_visible_in_filter(self, tool_num: int, filter_bank: str) -> bool:
        """Check if a tool should be visible given the current filter settings."""
        if not filter_bank:
            return True
        node = self._nodes.get(tool_num)
        if not node:
            return False
        # Primary bank always matches
        if node.bank == filter_bank:
            return True
        # Extension banks only if checkbox is checked
        if self.show_extensions.isChecked():
            return filter_bank in node.extension_banks
        return False

    def _draw_graph(self):
        """Draw the graph on the scene."""
        self._scene.clear()
        self._node_items.clear()

        filter_bank = None
        filter_text = self.bank_filter.currentText()
        if filter_text.startswith("Bank $"):
            filter_bank = filter_text[-2:]

        # Draw edges first (behind nodes)
        for tool_num, node in self._nodes.items():
            # Check visibility based on filter and extension settings
            if not self._tool_visible_in_filter(tool_num, filter_bank):
                continue

            for dep in node.dependencies:
                dep_node = self._nodes.get(dep)
                if not dep_node:
                    continue
                if not self._tool_visible_in_filter(dep, filter_bank):
                    continue

                # Calculate edge endpoints
                start = QPointF(dep_node.x, dep_node.y + self.NODE_RADIUS)
                end = QPointF(node.x, node.y - self.NODE_RADIUS)

                arrow = DependencyArrow(start, end)
                self._scene.addItem(arrow)

        # Draw nodes
        for tool_num, node in self._nodes.items():
            # Check visibility based on filter and extension settings
            if not self._tool_visible_in_filter(tool_num, filter_bank):
                continue

            rect = QRectF(
                node.x - self.NODE_RADIUS,
                node.y - self.NODE_RADIUS,
                self.NODE_RADIUS * 2,
                self.NODE_RADIUS * 2
            )

            # Pass filter_bank so node can style itself for extension view
            item = ToolNodeItem(node, rect, filter_bank)
            self._scene.addItem(item)
            self._node_items[tool_num] = item

            # Check if this is an extension view (tool not native to filtered bank)
            is_extension = (
                filter_bank is not None and
                node.bank != filter_bank and
                filter_bank in node.extension_banks
            )

            # Add label
            if self.show_labels.isChecked():
                # Tool number with extension indicator
                tool_label = f"${tool_num:02X}"
                if is_extension:
                    tool_label += "*"  # Asterisk indicates extension
                label = self._scene.addText(
                    tool_label,
                    QFont("Consolas", 8, QFont.Bold)
                )
                label.setDefaultTextColor(QColor(255, 255, 255))
                label.setPos(node.x - 12, node.y - 8)

                # Name label below with bank indicator for extensions
                if is_extension:
                    name_text = f"{node.name}\n(main: ${node.bank})"
                    name_label = self._scene.addText(
                        name_text,
                        QFont("Segoe UI", 6)
                    )
                    name_label.setDefaultTextColor(QColor(180, 180, 180))
                else:
                    name_label = self._scene.addText(
                        node.name,
                        QFont("Segoe UI", 7)
                    )
                    name_label.setDefaultTextColor(QColor(200, 200, 200))
                name_label.setPos(
                    node.x - name_label.boundingRect().width() / 2,
                    node.y + self.NODE_RADIUS + 2
                )

        # Fit view
        self._scene.setSceneRect(
            self._scene.itemsBoundingRect().adjusted(-50, -50, 50, 50)
        )

    def _wheel_event(self, event: QWheelEvent):
        """Handle mouse wheel for zooming."""
        if event.modifiers() & Qt.ControlModifier:
            factor = 1.15 if event.angleDelta().y() > 0 else 1 / 1.15
            self._view.scale(factor, factor)
            event.accept()
        else:
            QGraphicsView.wheelEvent(self._view, event)

    def _on_filter_changed(self):
        """Handle filter change."""
        self._draw_graph()

    def mousePressEvent(self, event):
        """Handle mouse clicks."""
        super().mousePressEvent(event)

        # Check if click was on a node
        view_pos = self._view.mapFromParent(event.pos())
        scene_pos = self._view.mapToScene(view_pos)

        for tool_num, item in self._node_items.items():
            if item.contains(scene_pos - item.pos()):
                self._show_node_details(tool_num)
                self.tool_selected.emit(tool_num, self._nodes[tool_num].name)
                break

    def _show_node_details(self, tool_num: int):
        """Show details for a tool node."""
        node = self._nodes.get(tool_num)
        if not node:
            return

        deps = [TOOL_NAMES.get(d, f"${d:02X}") for d in node.dependencies]
        deps_str = ", ".join(deps) if deps else "None"

        dependents = [TOOL_NAMES.get(d, f"${d:02X}") for d in node.dependents]
        dependents_str = ", ".join(dependents) if dependents else "None"

        # Show bank info including any extensions
        if node.has_cross_bank_code:
            bank_info = f"Bank ${node.bank} (extensions in ${', $'.join(node.extension_banks)})"
        else:
            bank_info = f"Bank ${node.bank}"

        details = (
            f"<b>{node.name}</b> (${node.tool_number:02X}) - {bank_info}<br>"
            f"Startup Order: #{node.startup_order}<br>"
            f"Depends on: {deps_str}<br>"
            f"Required by: {dependents_str}"
        )
        self.details_label.setText(details)

    def highlight_tool(self, tool_number: int):
        """Highlight a specific tool node."""
        if tool_number in self._node_items:
            item = self._node_items[tool_number]
            item.setSelected(True)
            self._view.centerOn(item)
            self._show_node_details(tool_number)

    def get_startup_order(self) -> list[tuple[int, str]]:
        """Get the proper startup order for all tools."""
        ordered = sorted(
            self._nodes.values(),
            key=lambda n: n.startup_order
        )
        return [(n.tool_number, n.name) for n in ordered]

    def _show_context_menu(self, pos):
        """Show context menu for graph items."""
        scene_pos = self._view.mapToScene(pos)

        menu = QMenu(self)

        # Check if clicked on a node
        clicked_tool = None
        for tool_num, item in self._node_items.items():
            if item.contains(scene_pos - item.pos()):
                clicked_tool = tool_num
                break

        if clicked_tool is not None:
            node = self._nodes[clicked_tool]

            copy_name = QAction("Copy Tool Name", self)
            copy_name.triggered.connect(
                lambda: QApplication.clipboard().setText(node.name)
            )
            menu.addAction(copy_name)

            copy_num = QAction("Copy Tool Number", self)
            copy_num.triggered.connect(
                lambda: QApplication.clipboard().setText(f"${node.tool_number:02X}")
            )
            menu.addAction(copy_num)

            menu.addSeparator()

            copy_deps = QAction("Copy Dependencies", self)
            deps = [TOOL_NAMES.get(d, f"${d:02X}") for d in node.dependencies]
            deps_str = ", ".join(deps) if deps else "None"
            copy_deps.triggered.connect(
                lambda: QApplication.clipboard().setText(
                    f"{node.name} depends on: {deps_str}"
                )
            )
            menu.addAction(copy_deps)

            copy_info = QAction("Copy Tool Info", self)
            bank_info = f"Bank ${node.bank}"
            if node.has_cross_bank_code:
                bank_info += f" (extensions in ${', $'.join(node.extension_banks)})"
            copy_info.triggered.connect(
                lambda bi=bank_info: QApplication.clipboard().setText(
                    f"{node.name} (${node.tool_number:02X}) - {bi}, "
                    f"Startup #{node.startup_order}"
                )
            )
            menu.addAction(copy_info)

        else:
            # Generic graph actions
            copy_order = QAction("Copy Startup Order", self)
            copy_order.triggered.connect(self._copy_startup_order)
            menu.addAction(copy_order)

            copy_all = QAction("Copy All Dependencies", self)
            copy_all.triggered.connect(self._copy_all_dependencies)
            menu.addAction(copy_all)

        if menu.actions():
            menu.exec_(self._view.viewport().mapToGlobal(pos))

    def _copy_startup_order(self):
        """Copy startup order to clipboard."""
        lines = ["Tool Startup Order:"]
        for num, name in self.get_startup_order():
            lines.append(f"  {len(lines)}. {name} (${num:02X})")
        QApplication.clipboard().setText("\n".join(lines))

    def _copy_all_dependencies(self):
        """Copy all tool dependencies to clipboard."""
        lines = ["Tool Dependencies:"]
        for node in sorted(self._nodes.values(), key=lambda n: n.tool_number):
            deps = [TOOL_NAMES.get(d, f"${d:02X}") for d in node.dependencies]
            deps_str = ", ".join(deps) if deps else "None"
            lines.append(f"  {node.name} (${node.tool_number:02X}): {deps_str}")
        QApplication.clipboard().setText("\n".join(lines))
