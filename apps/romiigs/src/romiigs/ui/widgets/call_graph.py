"""Call Graph Visualization Widget.

Interactive directed graph visualization showing function call relationships
extracted from ROM disassembly analysis.
"""

import math
from dataclasses import dataclass, field
from typing import Optional, TYPE_CHECKING

from PySide6.QtWidgets import (
    QGraphicsView, QGraphicsScene, QGraphicsEllipseItem, QGraphicsLineItem,
    QGraphicsTextItem, QWidget, QVBoxLayout, QHBoxLayout, QComboBox,
    QCheckBox, QLabel, QToolButton, QGraphicsRectItem, QPushButton,
    QSplitter, QTextEdit, QGroupBox, QSlider, QMenu, QApplication
)
from PySide6.QtCore import Qt, Signal, QRectF, QPointF
from PySide6.QtGui import QAction
from PySide6.QtGui import (
    QBrush, QColor, QPen, QFont, QPainter, QWheelEvent,
    QLinearGradient, QPainterPath, QContextMenuEvent
)

from romiigs.ui.themes import ThemeManager, ThemeColors

if TYPE_CHECKING:
    from ...core.disasm import Disassembler


@dataclass
class CallNode:
    """Represents a function/subroutine in the call graph."""
    address: int
    name: str
    component: str = ""
    call_count: int = 0  # How many times this is called
    calls_to: list[int] = field(default_factory=list)  # Addresses this calls
    called_by: list[int] = field(default_factory=list)  # Addresses that call this
    is_entry_point: bool = False
    is_leaf: bool = False  # True if this calls nothing


# Color scheme for call graph nodes
NODE_COLORS = {
    'entry_point': QColor(255, 180, 100, 200),   # Orange - entry points
    'leaf': QColor(100, 200, 100, 200),           # Green - leaf functions
    'internal': QColor(130, 180, 230, 200),       # Blue - internal functions
    'recursive': QColor(230, 100, 100, 200),      # Red - recursive
    'library': QColor(180, 130, 230, 200),        # Purple - library calls
    'selected': QColor(255, 255, 100, 200),       # Yellow - selected
    'highlighted': QColor(255, 200, 200, 200),    # Light red - highlighted
}


class CallNodeItem(QGraphicsEllipseItem):
    """Interactive node representing a function in the call graph."""

    def __init__(self, node: CallNode, x: float, y: float, radius: float = 35):
        super().__init__(-radius, -radius, radius * 2, radius * 2)
        self.node = node
        self.radius = radius
        self.setPos(x, y)

        # Determine node color based on type
        if node.is_entry_point:
            color = NODE_COLORS['entry_point']
        elif node.is_leaf:
            color = NODE_COLORS['leaf']
        elif node.address in node.calls_to:  # Self-call = recursive
            color = NODE_COLORS['recursive']
        else:
            color = NODE_COLORS['internal']

        self._base_color = color
        self._update_appearance()

        self.setFlag(QGraphicsEllipseItem.ItemIsSelectable, True)
        self.setAcceptHoverEvents(True)

        # Add label
        self._label = QGraphicsTextItem(self)
        self._label.setDefaultTextColor(QColor(220, 220, 220))
        font = QFont("Consolas", 8)
        self._label.setFont(font)

        # Use name or address
        label_text = node.name if node.name else f"${node.address:06X}"
        if len(label_text) > 12:
            label_text = label_text[:10] + "..."
        self._label.setPlainText(label_text)

        # Center label below node
        text_rect = self._label.boundingRect()
        self._label.setPos(-text_rect.width() / 2, radius + 2)

    def _update_appearance(self):
        """Update visual appearance."""
        self.setBrush(QBrush(self._base_color))
        pen = QPen(self._base_color.darker(150))
        pen.setWidth(2)
        self.setPen(pen)

    def hoverEnterEvent(self, event):
        """Highlight on hover."""
        self.setBrush(QBrush(NODE_COLORS['highlighted']))
        self.update()
        super().hoverEnterEvent(event)

    def hoverLeaveEvent(self, event):
        """Restore on hover leave."""
        if not self.isSelected():
            self._update_appearance()
        super().hoverLeaveEvent(event)

    def itemChange(self, change, value):
        """Handle selection changes."""
        if change == QGraphicsEllipseItem.ItemSelectedChange:
            if value:
                self.setBrush(QBrush(NODE_COLORS['selected']))
            else:
                self._update_appearance()
        return super().itemChange(change, value)


class CallArrow(QGraphicsLineItem):
    """Directed arrow showing a function call relationship."""

    def __init__(self, start: QPointF, end: QPointF, is_recursive: bool = False):
        # Calculate line from edge of start node to edge of end node
        super().__init__(start.x(), start.y(), end.x(), end.y())

        color = QColor(200, 100, 100) if is_recursive else QColor(100, 150, 200, 180)
        pen = QPen(color)
        pen.setWidth(2 if is_recursive else 1)
        self.setPen(pen)

        self.is_recursive = is_recursive

        # Store for arrowhead drawing
        self._start = start
        self._end = end
        self._color = color

    def paint(self, painter: QPainter, option, widget):
        """Paint arrow with arrowhead."""
        super().paint(painter, option, widget)

        # Draw arrowhead
        line_angle = math.atan2(
            self._end.y() - self._start.y(),
            self._end.x() - self._start.x()
        )

        arrow_size = 10
        arrow_angle = 0.5  # radians

        # Arrowhead points
        p1 = QPointF(
            self._end.x() - arrow_size * math.cos(line_angle - arrow_angle),
            self._end.y() - arrow_size * math.sin(line_angle - arrow_angle)
        )
        p2 = QPointF(
            self._end.x() - arrow_size * math.cos(line_angle + arrow_angle),
            self._end.y() - arrow_size * math.sin(line_angle + arrow_angle)
        )

        # Draw arrowhead
        path = QPainterPath()
        path.moveTo(self._end)
        path.lineTo(p1)
        path.lineTo(p2)
        path.lineTo(self._end)

        painter.setBrush(QBrush(self._color))
        painter.setPen(Qt.NoPen)
        painter.drawPath(path)


class CallGraphWidget(QWidget):
    """Interactive call graph visualization widget.

    Shows function call relationships extracted from disassembly analysis.
    Supports filtering, zooming, panning, and navigation.

    Signals:
        function_selected: Emitted when a function node is clicked.
                          Parameters: (address: int, name: str)
        navigate_to_address: Emitted when user wants to navigate to an address.
                            Parameters: (address: int)
    """

    function_selected = Signal(int, str)
    navigate_to_address = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._nodes: dict[int, CallNode] = {}
        self._node_items: dict[int, CallNodeItem] = {}
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(5, 5, 5, 5)

        # Toolbar
        toolbar = QHBoxLayout()

        # Filter by component
        toolbar.addWidget(QLabel("Component:"))
        self.component_combo = QComboBox()
        self.component_combo.addItem("All Components")
        self.component_combo.currentTextChanged.connect(self._on_filter_changed)
        toolbar.addWidget(self.component_combo)

        # Depth slider
        toolbar.addWidget(QLabel("Depth:"))
        self.depth_slider = QSlider(Qt.Horizontal)
        self.depth_slider.setRange(1, 10)
        self.depth_slider.setValue(3)
        self.depth_slider.setMaximumWidth(100)
        self.depth_slider.valueChanged.connect(self._on_depth_changed)
        toolbar.addWidget(self.depth_slider)
        self.depth_label = QLabel("3")
        toolbar.addWidget(self.depth_label)

        # Toggle options
        self.show_labels_cb = QCheckBox("Labels")
        self.show_labels_cb.setChecked(True)
        self.show_labels_cb.toggled.connect(self._on_toggle_labels)
        toolbar.addWidget(self.show_labels_cb)

        self.show_leaf_cb = QCheckBox("Leaf Functions")
        self.show_leaf_cb.setChecked(True)
        self.show_leaf_cb.toggled.connect(self._on_filter_changed)
        toolbar.addWidget(self.show_leaf_cb)

        # Reset view button
        reset_btn = QPushButton("Reset View")
        reset_btn.setToolTip("Reset graph view to default zoom and position")
        reset_btn.clicked.connect(self._reset_view)
        toolbar.addWidget(reset_btn)

        toolbar.addStretch()
        layout.addLayout(toolbar)

        # Main content - splitter with graph and details
        splitter = QSplitter(Qt.Horizontal)

        # Graph view
        self.scene = QGraphicsScene()
        self.view = QGraphicsView(self.scene)
        self.view.setRenderHints(
            QPainter.Antialiasing | QPainter.SmoothPixmapTransform
        )
        self.view.setDragMode(QGraphicsView.ScrollHandDrag)
        self.view.setBackgroundBrush(QBrush(QColor(30, 30, 30)))
        self.view.setTransformationAnchor(QGraphicsView.AnchorUnderMouse)
        self.view.setContextMenuPolicy(Qt.CustomContextMenu)
        self.view.customContextMenuRequested.connect(self._show_context_menu)
        splitter.addWidget(self.view)

        # Details panel
        details_widget = QWidget()
        details_layout = QVBoxLayout(details_widget)

        # Function details
        details_group = QGroupBox("Function Details")
        details_inner = QVBoxLayout(details_group)

        self.func_name_label = QLabel("Select a function")
        details_inner.addWidget(self.func_name_label)

        self.func_addr_label = QLabel("")
        details_inner.addWidget(self.func_addr_label)

        self.func_component_label = QLabel("")
        details_inner.addWidget(self.func_component_label)

        details_layout.addWidget(details_group)

        # Callers list
        callers_group = QGroupBox("Called By")
        callers_layout = QVBoxLayout(callers_group)
        self.callers_text = QTextEdit()
        self.callers_text.setReadOnly(True)
        self.callers_text.setMaximumHeight(150)
        callers_layout.addWidget(self.callers_text)
        details_layout.addWidget(callers_group)

        # Callees list
        callees_group = QGroupBox("Calls To")
        callees_layout = QVBoxLayout(callees_group)
        self.callees_text = QTextEdit()
        self.callees_text.setReadOnly(True)
        self.callees_text.setMaximumHeight(150)
        callees_layout.addWidget(self.callees_text)
        details_layout.addWidget(callees_group)

        # Navigate button
        self.navigate_btn = QPushButton("Navigate to Address")
        self.navigate_btn.setToolTip("Go to selected function address in disassembly")
        self.navigate_btn.setEnabled(False)
        self.navigate_btn.clicked.connect(self._on_navigate_clicked)
        details_layout.addWidget(self.navigate_btn)

        details_layout.addStretch()
        splitter.addWidget(details_widget)

        splitter.setSizes([600, 200])
        layout.addWidget(splitter)

        # Legend
        legend_layout = QHBoxLayout()
        legend_items = [
            ("Entry Point", NODE_COLORS['entry_point']),
            ("Leaf Function", NODE_COLORS['leaf']),
            ("Internal", NODE_COLORS['internal']),
            ("Recursive", NODE_COLORS['recursive']),
        ]
        self._legend_swatches: list[tuple[QLabel, QColor]] = []
        for name, color in legend_items:
            swatch = QLabel()
            swatch.setFixedSize(16, 16)
            legend_layout.addWidget(swatch)
            legend_layout.addWidget(QLabel(name))
            legend_layout.addSpacing(10)
            self._legend_swatches.append((swatch, color))
        legend_layout.addStretch()
        layout.addLayout(legend_layout)

        # Connect scene selection
        self.scene.selectionChanged.connect(self._on_selection_changed)

        # Subscribe to theme for restyling.
        mgr = ThemeManager.instance()
        mgr.theme_changed.connect(self._apply_theme)
        self._apply_theme(mgr.colors)

    def _apply_theme(self, colors: ThemeColors) -> None:
        """Recolor theme-aware widgets when the theme changes."""
        # Function-name header uses warning (orange/gold) to match the
        # entry-point accent semantics.
        self.func_name_label.setStyleSheet(
            f"font-weight: bold; color: {colors.warning};"
        )
        for swatch, color in getattr(self, "_legend_swatches", []):
            swatch.setStyleSheet(
                f"background-color: {color.name()}; "
                f"border: 1px solid {colors.border};"
            )

    def set_call_data(self, nodes: dict[int, CallNode]):
        """Set the call graph data.

        Args:
            nodes: Dictionary mapping addresses to CallNode objects.
        """
        self._nodes = nodes
        self._update_component_filter()
        self._rebuild_graph()

    def build_from_disassembly(self, disasm: "Disassembler", start: int, end: int):
        """Build call graph from disassembly analysis.

        Args:
            disasm: Disassembler with analyzed code.
            start: Start address of range.
            end: End address of range.
        """
        nodes = {}

        # Build nodes from symbols and branch targets
        for addr in range(start, end):
            if addr in disasm.symbols:
                node = CallNode(
                    address=addr,
                    name=disasm.symbols[addr],
                    is_entry_point=True
                )
                nodes[addr] = node

        # Add branch targets as nodes
        for target in disasm.branch_targets:
            if start <= target <= end and target not in nodes:
                nodes[target] = CallNode(
                    address=target,
                    name=disasm.symbols.get(target, f"sub_{target:06X}")
                )

        # Build call relationships from disassembled lines
        # This would need actual disasm line analysis
        # For now, use branch targets as approximation

        self.set_call_data(nodes)

    def _update_component_filter(self):
        """Update component filter dropdown."""
        components = set()
        for node in self._nodes.values():
            if node.component:
                components.add(node.component)

        self.component_combo.blockSignals(True)
        self.component_combo.clear()
        self.component_combo.addItem("All Components")
        for comp in sorted(components):
            self.component_combo.addItem(comp)
        self.component_combo.blockSignals(False)

    def _rebuild_graph(self):
        """Rebuild the graph visualization."""
        self.scene.clear()
        self._node_items.clear()

        if not self._nodes:
            return

        # Filter nodes
        filtered_nodes = self._get_filtered_nodes()
        if not filtered_nodes:
            return

        # Layout algorithm - hierarchical based on call depth
        positions = self._calculate_layout(filtered_nodes)

        # Create node items
        for addr, node in filtered_nodes.items():
            if addr in positions:
                x, y = positions[addr]
                item = CallNodeItem(node, x, y)
                self.scene.addItem(item)
                self._node_items[addr] = item

        # Create arrows for call relationships
        for addr, node in filtered_nodes.items():
            if addr not in self._node_items:
                continue

            start_item = self._node_items[addr]
            start_pos = start_item.pos()

            for target_addr in node.calls_to:
                if target_addr in self._node_items:
                    end_item = self._node_items[target_addr]
                    end_pos = end_item.pos()

                    # Calculate edge points (from node perimeter)
                    angle = math.atan2(
                        end_pos.y() - start_pos.y(),
                        end_pos.x() - start_pos.x()
                    )

                    node_radius = 35  # Match CallNodeItem default radius
                    start_edge = QPointF(
                        start_pos.x() + node_radius * math.cos(angle),
                        start_pos.y() + node_radius * math.sin(angle)
                    )
                    end_edge = QPointF(
                        end_pos.x() - node_radius * math.cos(angle),
                        end_pos.y() - node_radius * math.sin(angle)
                    )

                    is_recursive = target_addr == addr
                    arrow = CallArrow(start_edge, end_edge, is_recursive)
                    self.scene.addItem(arrow)

        # Fit view to content with padding, but don't shrink nodes too small
        bounds = self.scene.itemsBoundingRect()
        if not bounds.isEmpty():
            # Add padding around the scene
            padding = 50
            bounds.adjust(-padding, -padding, padding, padding)
            self.view.setSceneRect(bounds)

            # Reset transform and fit, but limit minimum zoom
            self.view.resetTransform()
            self.view.fitInView(bounds, Qt.KeepAspectRatio)

            # Ensure nodes don't get too small - minimum scale of 0.5
            current_scale = self.view.transform().m11()
            if current_scale < 0.5:
                # Reset and apply minimum scale
                self.view.resetTransform()
                self.view.scale(0.5, 0.5)
                self.view.centerOn(bounds.center())

    def _get_filtered_nodes(self) -> dict[int, CallNode]:
        """Get nodes matching current filter settings."""
        filtered = {}

        component_filter = self.component_combo.currentText()
        show_leaf = self.show_leaf_cb.isChecked()
        max_depth = self.depth_slider.value()

        for addr, node in self._nodes.items():
            # Component filter
            if component_filter != "All Components":
                if node.component != component_filter:
                    continue

            # Leaf filter
            if not show_leaf and node.is_leaf:
                continue

            filtered[addr] = node

        return filtered

    def _calculate_layout(self, nodes: dict[int, CallNode]) -> dict[int, tuple[float, float]]:
        """Calculate node positions using hierarchical layout.

        Returns:
            Dictionary mapping addresses to (x, y) positions.
        """
        positions = {}

        # Calculate depths (entry points at top, leaf at bottom)
        depths = {}
        for addr, node in nodes.items():
            if node.is_entry_point:
                depths[addr] = 0
            elif node.is_leaf:
                depths[addr] = 3
            else:
                depths[addr] = 1

        # Group by depth
        by_depth = {}
        for addr, depth in depths.items():
            by_depth.setdefault(depth, []).append(addr)

        # Layout each depth level with generous spacing
        y_spacing = 150  # Vertical space between depth levels
        x_spacing = 120  # Horizontal space between nodes

        for depth, addrs in sorted(by_depth.items()):
            y = depth * y_spacing
            num_nodes = len(addrs)
            total_width = (num_nodes - 1) * x_spacing
            start_x = -total_width / 2

            for i, addr in enumerate(sorted(addrs)):
                x = start_x + i * x_spacing
                positions[addr] = (x, y)

        return positions

    def _on_filter_changed(self):
        """Handle filter changes."""
        self._rebuild_graph()

    def _on_depth_changed(self, value: int):
        """Handle depth slider change."""
        self.depth_label.setText(str(value))
        self._rebuild_graph()

    def _on_toggle_labels(self, checked: bool):
        """Toggle label visibility."""
        for item in self._node_items.values():
            item._label.setVisible(checked)

    def _reset_view(self):
        """Reset view to fit all content with minimum zoom."""
        bounds = self.scene.itemsBoundingRect()
        if bounds.isEmpty():
            return

        # Add padding
        padding = 50
        bounds.adjust(-padding, -padding, padding, padding)

        self.view.resetTransform()
        self.view.fitInView(bounds, Qt.KeepAspectRatio)

        # Ensure minimum scale of 0.5
        current_scale = self.view.transform().m11()
        if current_scale < 0.5:
            self.view.resetTransform()
            self.view.scale(0.5, 0.5)
            self.view.centerOn(bounds.center())

    def _on_selection_changed(self):
        """Handle node selection."""
        selected = self.scene.selectedItems()
        if not selected:
            self._clear_details()
            return

        item = selected[0]
        if isinstance(item, CallNodeItem):
            self._show_node_details(item.node)
            self.function_selected.emit(item.node.address, item.node.name)

    def _show_node_details(self, node: CallNode):
        """Show details for selected node."""
        self.func_name_label.setText(node.name or f"sub_{node.address:06X}")
        self.func_addr_label.setText(f"Address: ${node.address:06X}")
        self.func_component_label.setText(f"Component: {node.component or 'Unknown'}")

        # Show callers
        if node.called_by:
            caller_lines = []
            for addr in node.called_by:
                caller_node = self._nodes.get(addr)
                name = caller_node.name if caller_node else f"${addr:06X}"
                caller_lines.append(f"  ${addr:06X} - {name}")
            self.callers_text.setText("\n".join(caller_lines))
        else:
            self.callers_text.setText("  (none)")

        # Show callees
        if node.calls_to:
            callee_lines = []
            for addr in node.calls_to:
                callee_node = self._nodes.get(addr)
                name = callee_node.name if callee_node else f"${addr:06X}"
                callee_lines.append(f"  ${addr:06X} - {name}")
            self.callees_text.setText("\n".join(callee_lines))
        else:
            self.callees_text.setText("  (none - leaf function)")

        self.navigate_btn.setEnabled(True)
        self._selected_address = node.address

    def _clear_details(self):
        """Clear the details panel."""
        self.func_name_label.setText("Select a function")
        self.func_addr_label.setText("")
        self.func_component_label.setText("")
        self.callers_text.clear()
        self.callees_text.clear()
        self.navigate_btn.setEnabled(False)
        self._selected_address = None

    def _on_navigate_clicked(self):
        """Handle navigate button click."""
        if hasattr(self, '_selected_address') and self._selected_address:
            self.navigate_to_address.emit(self._selected_address)

    def wheelEvent(self, event: QWheelEvent):
        """Handle zoom with mouse wheel."""
        if event.modifiers() & Qt.ControlModifier:
            delta = event.angleDelta().y()
            factor = 1.15 if delta > 0 else 1 / 1.15
            self.view.scale(factor, factor)
            event.accept()
        else:
            super().wheelEvent(event)

    def _show_context_menu(self, pos):
        """Show context menu for graph items."""
        scene_pos = self.view.mapToScene(pos)
        item = self.scene.itemAt(scene_pos, self.view.transform())

        menu = QMenu(self)

        # Check if clicked on a node
        if isinstance(item, CallNodeItem):
            node = item.node

            copy_name = QAction("Copy Function Name", self)
            copy_name.triggered.connect(
                lambda: QApplication.clipboard().setText(node.name or f"sub_{node.address:06X}")
            )
            menu.addAction(copy_name)

            copy_addr = QAction("Copy Address", self)
            copy_addr.triggered.connect(
                lambda: QApplication.clipboard().setText(f"${node.address:06X}")
            )
            menu.addAction(copy_addr)

            menu.addSeparator()

            goto = QAction("Navigate to Address", self)
            goto.triggered.connect(lambda: self.navigate_to_address.emit(node.address))
            menu.addAction(goto)

            menu.addSeparator()

            copy_info = QAction("Copy Function Info", self)
            callers = len(node.called_by)
            callees = len(node.calls_to)
            copy_info.triggered.connect(
                lambda: QApplication.clipboard().setText(
                    f"{node.name or 'sub_' + hex(node.address)}: ${node.address:06X}, "
                    f"{callers} callers, {callees} callees"
                )
            )
            menu.addAction(copy_info)

        else:
            # Generic graph actions
            reset = QAction("Reset View", self)
            reset.triggered.connect(self._reset_view)
            menu.addAction(reset)

            menu.addSeparator()

            export = QAction("Copy Graph Summary", self)
            export.triggered.connect(self._copy_graph_summary)
            menu.addAction(export)

        if menu.actions():
            menu.exec_(self.view.viewport().mapToGlobal(pos))

    def _copy_graph_summary(self):
        """Copy a summary of the graph to clipboard."""
        lines = [f"Call Graph: {len(self._nodes)} functions"]
        lines.append("")

        entry_points = [n for n in self._nodes.values() if n.is_entry_point]
        lines.append(f"Entry points ({len(entry_points)}):")
        for node in sorted(entry_points, key=lambda x: x.address):
            lines.append(f"  ${node.address:06X} - {node.name}")

        leaf_funcs = [n for n in self._nodes.values() if n.is_leaf]
        lines.append(f"\nLeaf functions ({len(leaf_funcs)}):")
        for node in sorted(leaf_funcs, key=lambda x: x.address)[:20]:
            lines.append(f"  ${node.address:06X} - {node.name}")
        if len(leaf_funcs) > 20:
            lines.append(f"  ... and {len(leaf_funcs) - 20} more")

        QApplication.clipboard().setText("\n".join(lines))
