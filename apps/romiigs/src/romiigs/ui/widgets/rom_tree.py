"""ROM Tree Widget for displaying ROM structure."""

from PySide6.QtWidgets import QTreeWidget, QTreeWidgetItem, QMenu, QApplication
from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QColor, QAction

from ...core import RomFile


class RomTreeWidget(QTreeWidget):
    """Tree widget displaying ROM structure."""

    component_selected = Signal(object)  # Component or Bank
    address_selected = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setHeaderLabels(["Name", "Address", "Size"])
        self.itemClicked.connect(self._on_item_clicked)
        self.setContextMenuPolicy(Qt.CustomContextMenu)
        self.customContextMenuRequested.connect(self._show_context_menu)

        # Compact styling - reduce row padding, smaller font
        self.setStyleSheet("""
            QTreeWidget {
                font-size: 10px;
            }
            QTreeWidget::item {
                padding: 0px 2px;
                margin: 0px;
            }
            QTreeWidget::branch {
                padding: 0px;
            }
            QHeaderView::section {
                font-size: 9px;
                padding: 2px;
            }
        """)
        self.setIndentation(10)  # Reduce indentation

        # Configure header - Name stretches, Address/Size fit content tightly
        from PySide6.QtWidgets import QHeaderView
        self.header().setMinimumSectionSize(10)  # Allow tight columns
        self.header().setSectionResizeMode(0, QHeaderView.ResizeMode.Stretch)  # Name stretches
        self.header().setSectionResizeMode(1, QHeaderView.ResizeMode.ResizeToContents)  # Address fits
        self.header().setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)  # Size fits

    def set_rom(self, rom: RomFile) -> None:
        """Populate tree with ROM structure."""
        self.clear()

        if not rom:
            return

        # ROM info root
        rom_item = QTreeWidgetItem([rom.rom_name, "", f"{rom.size_kb}KB"])
        rom_item.setData(0, Qt.UserRole, rom)
        self.addTopLevelItem(rom_item)

        # Banks
        banks_item = QTreeWidgetItem(["Banks"])
        rom_item.addChild(banks_item)

        for bank_id in sorted(rom.banks.keys(), key=lambda x: x.value):
            bank = rom.banks[bank_id]
            bank_item = QTreeWidgetItem([
                f"Bank ${bank_id.value:02X}",
                f"${bank.address:06X}",
                "64KB"
            ])
            bank_item.setData(0, Qt.UserRole, bank)
            banks_item.addChild(bank_item)

            # Add components that fall within this bank's address range
            bank_start = bank.address
            bank_end = bank.address + len(bank.data)
            for comp in rom.components:
                if bank_start <= comp.address < bank_end:
                    comp_item = QTreeWidgetItem([
                        comp.name,
                        f"${comp.address:06X}",
                        f"{comp.size:,}"
                    ])
                    comp_item.setData(0, Qt.UserRole, comp)
                    # Set background color hint with contrasting foreground
                    bg_color = QColor(comp.color).lighter(180)
                    comp_item.setBackground(0, bg_color)
                    # Use dark text on light backgrounds for readability
                    # Calculate luminance to determine if background is light
                    luminance = 0.299 * bg_color.red() + 0.587 * bg_color.green() + 0.114 * bg_color.blue()
                    if luminance > 128:
                        comp_item.setForeground(0, QColor("#1A1A1A"))  # Dark text on light bg
                    else:
                        comp_item.setForeground(0, QColor("#FFFFFF"))  # White text on dark bg
                    bank_item.addChild(comp_item)

        # Expand root and banks
        rom_item.setExpanded(True)
        banks_item.setExpanded(True)

    def _on_item_clicked(self, item: QTreeWidgetItem, column: int) -> None:
        """Handle item click."""
        data = item.data(0, Qt.UserRole)
        if data:
            self.component_selected.emit(data)
            if hasattr(data, 'address'):
                self.address_selected.emit(data.address)

    def _show_context_menu(self, pos):
        """Show context menu for tree items."""
        item = self.itemAt(pos)
        if not item:
            return

        data = item.data(0, Qt.UserRole)
        menu = QMenu(self)

        # Copy name action
        copy_name = QAction("Copy Name", self)
        copy_name.triggered.connect(lambda: QApplication.clipboard().setText(item.text(0)))
        menu.addAction(copy_name)

        # Copy address if available
        if hasattr(data, 'address'):
            copy_addr = QAction("Copy Address", self)
            copy_addr.triggered.connect(
                lambda: QApplication.clipboard().setText(f"${data.address:06X}")
            )
            menu.addAction(copy_addr)

            menu.addSeparator()

            # Go to address
            goto = QAction("Go to Address", self)
            goto.triggered.connect(lambda: self.address_selected.emit(data.address))
            menu.addAction(goto)

        # Component-specific actions
        if hasattr(data, 'size') and hasattr(data, 'name'):
            menu.addSeparator()
            copy_info = QAction("Copy Component Info", self)
            copy_info.triggered.connect(
                lambda: QApplication.clipboard().setText(
                    f"{data.name}: ${data.address:06X}, {data.size:,} bytes"
                )
            )
            menu.addAction(copy_info)

        menu.exec_(self.viewport().mapToGlobal(pos))
