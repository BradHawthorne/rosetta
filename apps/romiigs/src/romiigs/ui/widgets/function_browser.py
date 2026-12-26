"""Function Browser widget for navigating toolbox functions by tool number.

Displays all Apple IIGS toolbox functions organized by tool number with
search capability and inline documentation display.
"""

from typing import Optional
from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QTreeWidget, QTreeWidgetItem,
    QLineEdit, QLabel, QComboBox, QGroupBox, QTextEdit, QMenu, QApplication
)
from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QFont, QColor, QAction

from ...core.rom_definitions import (
    RomDefinitionLoader, ComponentDef, FunctionDef
)
from romiigs.ui.themes import ThemeAwareMixin, ThemeColors


class FunctionBrowserWidget(ThemeAwareMixin, QWidget):
    """
    Widget for browsing Apple IIGS Toolbox functions by tool number.

    Features:
    - Hierarchical view: Tool → Functions
    - Search/filter by function name or number
    - Filter by tool
    - Click to view function details
    - Double-click to navigate to tool component address
    """

    address_selected = Signal(int)  # Emitted when user wants to navigate to address
    tool_selected = Signal(str, int)  # Emitted with tool name and number

    # Tool number to color mapping
    TOOL_COLORS = {
        0x01: QColor(244, 67, 54),    # Tool Locator - Red
        0x02: QColor(33, 150, 243),   # Memory Manager - Blue
        0x03: QColor(76, 175, 80),    # Misc Tools - Green
        0x04: QColor(156, 39, 176),   # QuickDraw - Purple
        0x05: QColor(255, 152, 0),    # Desk Manager - Orange
        0x06: QColor(0, 188, 212),    # Event Manager - Cyan
        0x07: QColor(139, 195, 74),   # Scheduler - Light Green
        0x08: QColor(233, 30, 99),    # Sound Manager - Pink
        0x09: QColor(63, 81, 181),    # ADB Manager - Indigo
        0x0A: QColor(255, 87, 34),    # SANE - Deep Orange
        0x0B: QColor(121, 85, 72),    # Integer Math - Brown
        0x0C: QColor(96, 125, 139),   # Text Tools - Blue Grey
        0x0E: QColor(103, 58, 183),   # Window Manager - Deep Purple
        0x0F: QColor(0, 150, 136),    # Menu Manager - Teal
        0x10: QColor(205, 220, 57),   # Control Manager - Lime
        0x14: QColor(255, 193, 7),    # LineEdit - Amber
        0x15: QColor(158, 158, 158),  # Dialog Manager - Grey
        0x16: QColor(244, 143, 177),  # Scrap Manager - Pink Light
        0x19: QColor(129, 212, 250),  # Note Synthesizer - Light Blue
        0x1A: QColor(165, 214, 167),  # Note Sequencer - Light Green
        0x1B: QColor(255, 224, 178),  # Font Manager - Orange Light
        0x1C: QColor(179, 157, 219),  # List Manager - Purple Light
    }

    def __init__(self, parent=None):
        super().__init__(parent)
        self._loader = RomDefinitionLoader()
        self._components: list[ComponentDef] = []
        self._rom_id = "ROM04"  # Default ROM
        self._setup_ui()
        self._load_functions()
        self._subscribe_theme()

    def _apply_theme(self, colors: ThemeColors) -> None:
        if hasattr(self, "detail_number"):
            self.detail_number.setStyleSheet(f"color: {colors.link};")
        if hasattr(self, "detail_component"):
            self.detail_component.setStyleSheet(f"color: {colors.muted_foreground};")
        if hasattr(self, "stats_label"):
            self.stats_label.setStyleSheet(
                f"color: {colors.muted_foreground}; font-size: 9px;"
            )

    def _setup_ui(self):
        """Set up the widget UI."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(5, 5, 5, 5)
        layout.setSpacing(5)

        # Header
        header = QLabel("Toolbox Functions")
        header.setFont(QFont("Segoe UI", 10, QFont.Bold))
        layout.addWidget(header)

        # Filter row
        filter_layout = QHBoxLayout()

        self.tool_filter = QComboBox()
        self.tool_filter.addItem("All Tools")
        self.tool_filter.setMinimumWidth(60)
        self.tool_filter.currentTextChanged.connect(self._apply_filter)
        filter_layout.addWidget(self.tool_filter)

        self.search_box = QLineEdit()
        self.search_box.setPlaceholderText("Search functions...")
        self.search_box.textChanged.connect(self._apply_filter)
        filter_layout.addWidget(self.search_box)

        layout.addLayout(filter_layout)

        # Function tree (hierarchical: Tool → Functions)
        self.tree = QTreeWidget()
        self.tree.setHeaderLabels(["Name", "Number", "Tool"])
        self.tree.setColumnWidth(0, 160)
        self.tree.setColumnWidth(1, 60)
        self.tree.setColumnWidth(2, 50)
        self.tree.setFont(QFont("Consolas", 9))
        self.tree.setAlternatingRowColors(True)
        self.tree.setIndentation(15)
        self.tree.itemClicked.connect(self._on_item_clicked)
        self.tree.itemDoubleClicked.connect(self._on_item_double_clicked)
        self.tree.itemExpanded.connect(self._on_item_expanded)
        self.tree.setContextMenuPolicy(Qt.CustomContextMenu)
        self.tree.customContextMenuRequested.connect(self._show_context_menu)
        layout.addWidget(self.tree)

        # Details panel
        details_group = QGroupBox("Function Details")
        details_layout = QVBoxLayout(details_group)

        self.detail_name = QLabel("")
        self.detail_name.setFont(QFont("Consolas", 10, QFont.Bold))
        details_layout.addWidget(self.detail_name)

        self.detail_number = QLabel("")
        details_layout.addWidget(self.detail_number)

        self.detail_description = QTextEdit()
        self.detail_description.setReadOnly(True)
        self.detail_description.setMaximumHeight(80)
        self.detail_description.setFont(QFont("Segoe UI", 9))
        details_layout.addWidget(self.detail_description)

        self.detail_component = QLabel("")
        details_layout.addWidget(self.detail_component)

        layout.addWidget(details_group)

        # Statistics label
        self.stats_label = QLabel("")
        layout.addWidget(self.stats_label)

    def _load_functions(self):
        """Load toolbox functions from ROM definitions."""
        self._components = self._loader.get_all_components(self._rom_id)

        # Populate tool filter
        self.tool_filter.blockSignals(True)
        self.tool_filter.clear()
        self.tool_filter.addItem("All Tools")

        # Get unique tools sorted by number
        tools = []
        for comp in self._components:
            if comp.tool_number is not None and comp.functions:
                tools.append((comp.tool_number, comp.name))

        tools.sort(key=lambda x: x[0])
        for tool_num, tool_name in tools:
            self.tool_filter.addItem(f"${tool_num:02X} - {tool_name}")

        self.tool_filter.blockSignals(False)

        self._populate_tree()

    def _populate_tree(self):
        """Populate the tree with tools and functions."""
        self.tree.clear()

        filter_tool = self.tool_filter.currentText()
        search_text = self.search_box.text().lower()

        # Extract tool number from filter if specific tool selected
        filter_tool_num = None
        if filter_tool != "All Tools" and filter_tool.startswith("$"):
            try:
                filter_tool_num = int(filter_tool[1:3], 16)
            except ValueError:
                pass

        total_functions = 0
        total_tools = 0

        # Group by tool
        for comp in self._components:
            if comp.tool_number is None or not comp.functions:
                continue

            # Apply tool filter
            if filter_tool_num is not None and comp.tool_number != filter_tool_num:
                continue

            # Check if any functions match search
            matching_functions = []
            for func in comp.functions:
                if search_text:
                    name_match = search_text in func.name.lower()
                    desc_match = search_text in func.description.lower()
                    num_match = search_text in f"${func.number:04X}".lower()
                    if not (name_match or desc_match or num_match):
                        continue
                matching_functions.append(func)

            if not matching_functions and search_text:
                continue

            # Create tool item
            tool_item = QTreeWidgetItem([
                comp.name,
                f"${comp.tool_number:02X}",
                f"{len(comp.functions)} fn"
            ])
            tool_item.setData(0, Qt.UserRole, comp)
            tool_item.setData(0, Qt.UserRole + 1, "tool")

            # Color coding
            color = self.TOOL_COLORS.get(comp.tool_number, QColor(150, 150, 150))
            tool_item.setForeground(0, color)
            tool_item.setFont(0, QFont("Consolas", 9, QFont.Bold))

            # Add function children
            funcs_to_show = matching_functions if search_text else comp.functions
            for func in funcs_to_show:
                func_item = QTreeWidgetItem([
                    func.name,
                    f"${func.number:04X}",
                    ""
                ])
                func_item.setData(0, Qt.UserRole, func)
                func_item.setData(0, Qt.UserRole + 1, "function")
                func_item.setData(0, Qt.UserRole + 2, comp)  # Parent component
                tool_item.addChild(func_item)
                total_functions += 1

            self.tree.addTopLevelItem(tool_item)
            total_tools += 1

            # Expand if search is active or filter is specific tool
            if search_text or filter_tool_num is not None:
                tool_item.setExpanded(True)

        # Update stats
        self.stats_label.setText(f"{total_tools} tools, {total_functions} functions")

    def _apply_filter(self):
        """Apply current filters."""
        self._populate_tree()

    def _on_item_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle item click - show details."""
        item_type = item.data(0, Qt.UserRole + 1)
        data = item.data(0, Qt.UserRole)

        if item_type == "tool" and isinstance(data, ComponentDef):
            self._show_tool_details(data)
        elif item_type == "function" and isinstance(data, FunctionDef):
            comp = item.data(0, Qt.UserRole + 2)
            self._show_function_details(data, comp)

    def _on_item_double_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle double-click - navigate to address."""
        item_type = item.data(0, Qt.UserRole + 1)
        data = item.data(0, Qt.UserRole)

        if item_type == "tool" and isinstance(data, ComponentDef):
            self.address_selected.emit(data.address)
            self.tool_selected.emit(data.name, data.tool_number or 0)
        elif item_type == "function":
            comp = item.data(0, Qt.UserRole + 2)
            if comp:
                self.address_selected.emit(comp.address)
                self.tool_selected.emit(comp.name, comp.tool_number or 0)

    def _on_item_expanded(self, item: QTreeWidgetItem):
        """Handle item expansion."""
        pass  # Could lazy-load functions here if needed

    def _show_context_menu(self, pos):
        """Show context menu for tree items."""
        item = self.tree.itemAt(pos)
        if not item:
            return

        item_type = item.data(0, Qt.UserRole + 1)
        data = item.data(0, Qt.UserRole)
        menu = QMenu(self)

        if item_type == "tool" and isinstance(data, ComponentDef):
            # Tool context menu
            copy_name = QAction("Copy Tool Name", self)
            copy_name.triggered.connect(
                lambda: QApplication.clipboard().setText(data.name)
            )
            menu.addAction(copy_name)

            copy_num = QAction("Copy Tool Number", self)
            copy_num.triggered.connect(
                lambda: QApplication.clipboard().setText(f"${data.tool_number:02X}")
            )
            menu.addAction(copy_num)

            copy_addr = QAction("Copy Address", self)
            copy_addr.triggered.connect(
                lambda: QApplication.clipboard().setText(f"${data.address:06X}")
            )
            menu.addAction(copy_addr)

            menu.addSeparator()

            goto = QAction("Go to Address", self)
            goto.triggered.connect(lambda: self.address_selected.emit(data.address))
            menu.addAction(goto)

            menu.addSeparator()

            copy_info = QAction("Copy Tool Info", self)
            copy_info.triggered.connect(
                lambda: QApplication.clipboard().setText(
                    f"{data.name} (${data.tool_number:02X}): ${data.address:06X}, "
                    f"{len(data.functions)} functions"
                )
            )
            menu.addAction(copy_info)

        elif item_type == "function" and isinstance(data, FunctionDef):
            # Function context menu
            comp = item.data(0, Qt.UserRole + 2)

            copy_name = QAction("Copy Function Name", self)
            copy_name.triggered.connect(
                lambda: QApplication.clipboard().setText(data.name)
            )
            menu.addAction(copy_name)

            copy_num = QAction("Copy Function Number", self)
            copy_num.triggered.connect(
                lambda: QApplication.clipboard().setText(f"${data.number:04X}")
            )
            menu.addAction(copy_num)

            if comp:
                menu.addSeparator()

                goto = QAction("Go to Tool Address", self)
                goto.triggered.connect(lambda: self.address_selected.emit(comp.address))
                menu.addAction(goto)

            menu.addSeparator()

            copy_info = QAction("Copy Function Info", self)
            tool_name = comp.name if comp else "Unknown"
            copy_info.triggered.connect(
                lambda: QApplication.clipboard().setText(
                    f"{data.name} (${data.number:04X}) - {tool_name}"
                )
            )
            menu.addAction(copy_info)

        if menu.actions():
            menu.exec_(self.tree.viewport().mapToGlobal(pos))

    def _show_tool_details(self, comp: ComponentDef):
        """Show tool details in the details panel."""
        self.detail_name.setText(comp.name)
        self.detail_number.setText(
            f"Tool ${comp.tool_number:02X} | Address: ${comp.address:06X} | Size: {comp.size:,} bytes"
        )
        self.detail_description.setText(comp.description or "No description available.")
        self.detail_component.setText(
            f"{len(comp.functions)} functions | Doc: {comp.doc_ref or 'N/A'}"
        )

    def _show_function_details(self, func: FunctionDef, comp: Optional[ComponentDef]):
        """Show function details in the details panel."""
        self.detail_name.setText(func.name)

        tool_info = ""
        if comp:
            tool_info = f" | Tool: {comp.name}"

        self.detail_number.setText(
            f"Function ${func.number:04X}{tool_info}"
        )

        desc = func.description if func.description else "No description available."
        # Add calling convention info if available
        self.detail_description.setText(desc)

        if comp:
            self.detail_component.setText(
                f"Component: {comp.name} at ${comp.address:06X}"
            )
        else:
            self.detail_component.setText("")

    def set_rom_id(self, rom_id: str):
        """Set the ROM ID to load functions from."""
        self._rom_id = rom_id
        self._load_functions()

    def refresh(self):
        """Refresh the function list."""
        self._loader = RomDefinitionLoader()  # Clear cache
        self._load_functions()

    def get_function_at(self, func_number: int) -> Optional[tuple[ComponentDef, FunctionDef]]:
        """Get the function definition for a given function number."""
        return self._loader.get_function_by_number(self._rom_id, func_number)

    def highlight_tool(self, tool_number: int):
        """Highlight and scroll to a specific tool."""
        for i in range(self.tree.topLevelItemCount()):
            item = self.tree.topLevelItem(i)
            comp = item.data(0, Qt.UserRole)
            if isinstance(comp, ComponentDef) and comp.tool_number == tool_number:
                self.tree.setCurrentItem(item)
                self.tree.scrollToItem(item)
                item.setExpanded(True)
                self._show_tool_details(comp)
                break

    def highlight_function(self, func_number: int):
        """Highlight and scroll to a specific function."""
        for i in range(self.tree.topLevelItemCount()):
            tool_item = self.tree.topLevelItem(i)
            for j in range(tool_item.childCount()):
                func_item = tool_item.child(j)
                func = func_item.data(0, Qt.UserRole)
                if isinstance(func, FunctionDef) and func.number == func_number:
                    tool_item.setExpanded(True)
                    self.tree.setCurrentItem(func_item)
                    self.tree.scrollToItem(func_item)
                    comp = func_item.data(0, Qt.UserRole + 2)
                    self._show_function_details(func, comp)
                    return
