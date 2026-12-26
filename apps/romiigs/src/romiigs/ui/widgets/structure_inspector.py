"""Structure Inspector widget — overlays data structure field definitions on hex data.

Shows named fields, types, sizes, and decoded values for known structures
such as ToolDispatchEntry, EventRecord, WindowRecord, etc.
"""

from typing import Optional

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QComboBox,
    QTableWidget, QTableWidgetItem, QHeaderView, QGroupBox
)
from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QFont, QColor

from ...core.structure_defs import StructureDef, FieldDef, KNOWN_STRUCTURES
from ...core.region_map import RegionMap, RegionType


class StructureInspectorWidget(QWidget):
    """Interactive data structure viewer.

    Displays a table showing each field of a selected structure definition
    alongside the actual byte values extracted from ROM data.

    Signals:
        address_selected(int): Emitted when the user clicks a pointer field.
    """

    address_selected = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)

        self._data: Optional[bytes] = None
        self._base_address: int = 0
        self._current_address: int = -1  # -1 means no address set yet
        self._current_struct: Optional[StructureDef] = None
        self._region_map: Optional[RegionMap] = None

        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(4, 4, 4, 4)

        # Header: structure selector and address
        header = QHBoxLayout()
        header.addWidget(QLabel("Structure:"))

        self._struct_combo = QComboBox()
        self._struct_combo.addItem("(none)")
        for name in sorted(KNOWN_STRUCTURES.keys()):
            self._struct_combo.addItem(name)
        self._struct_combo.currentTextChanged.connect(self._on_struct_changed)
        header.addWidget(self._struct_combo)

        header.addWidget(QLabel("at"))
        self._addr_label = QLabel("(no address)")
        self._addr_label.setFont(QFont("Consolas", 10))
        header.addWidget(self._addr_label)
        header.addStretch()

        layout.addLayout(header)

        # Description
        self._desc_label = QLabel("")
        self._desc_label.setWordWrap(True)
        layout.addWidget(self._desc_label)

        # Field table
        self._table = QTableWidget()
        self._table.setColumnCount(5)
        self._table.setHorizontalHeaderLabels([
            "Offset", "Size", "Name", "Type", "Value"
        ])
        self._table.horizontalHeader().setStretchLastSection(True)
        self._table.horizontalHeader().setSectionResizeMode(
            QHeaderView.ResizeToContents
        )
        self._table.verticalHeader().setVisible(False)
        self._table.setSelectionBehavior(QTableWidget.SelectRows)
        self._table.setEditTriggers(QTableWidget.NoEditTriggers)
        self._table.setFont(QFont("Consolas", 9))
        self._table.cellDoubleClicked.connect(self._on_cell_double_clicked)
        layout.addWidget(self._table)

    # ------------------------------------------------------------------
    # Public API
    # ------------------------------------------------------------------

    def set_data(self, data: bytes, base_address: int = 0) -> None:
        """Set the ROM data buffer and its base address."""
        self._data = data
        self._base_address = base_address
        # If no address has been set yet, default to the base address
        if self._current_address < 0:
            self._current_address = base_address
            self._addr_label.setText(f"${base_address:06X}")

    def set_region_map(self, region_map: RegionMap) -> None:
        """Set a region map (used for context in tooltips)."""
        self._region_map = region_map

    def inspect_address(self, address: int,
                        struct_name: Optional[str] = None) -> None:
        """Show the structure at *address*.

        Args:
            address: Absolute ROM address to inspect.
            struct_name: Structure to use.  If ``None``, keeps the
                         current combo-box selection.
        """
        self._current_address = address
        self._addr_label.setText(f"${address:06X}")

        if struct_name and struct_name in KNOWN_STRUCTURES:
            idx = self._struct_combo.findText(struct_name)
            if idx >= 0:
                self._struct_combo.setCurrentIndex(idx)
        else:
            self._refresh_table()

    def set_structure(self, address: int, struct_def: StructureDef) -> None:
        """Directly set a structure definition and address."""
        self._current_address = address
        self._current_struct = struct_def
        self._addr_label.setText(f"${address:06X}")
        self._desc_label.setText(struct_def.description)
        self._refresh_table()

    # ------------------------------------------------------------------
    # Internals
    # ------------------------------------------------------------------

    def _on_struct_changed(self, name: str) -> None:
        if name in KNOWN_STRUCTURES:
            self._current_struct = KNOWN_STRUCTURES[name]
            self._desc_label.setText(self._current_struct.description)
        else:
            self._current_struct = None
            self._desc_label.setText("")
        self._refresh_table()

    def _refresh_table(self) -> None:
        self._table.setRowCount(0)

        if not self._current_struct or self._data is None:
            return

        struct = self._current_struct
        offset_in_data = self._current_address - self._base_address

        # Validate offset is within data bounds
        if offset_in_data < 0 or offset_in_data >= len(self._data):
            # Show a single row with an error message
            self._table.insertRow(0)
            self._table.setItem(0, 0, QTableWidgetItem("--"))
            self._table.setItem(0, 1, QTableWidgetItem("--"))
            msg = QTableWidgetItem(f"Address ${self._current_address:06X} outside ROM data")
            msg.setForeground(QColor(255, 100, 100))
            self._table.setItem(0, 2, msg)
            self._table.setItem(0, 3, QTableWidgetItem(""))
            self._table.setItem(0, 4, QTableWidgetItem(""))
            return

        for f in sorted(struct.fields, key=lambda x: x.offset):
            row = self._table.rowCount()
            self._table.insertRow(row)

            # Offset column
            self._table.setItem(row, 0, QTableWidgetItem(f"+{f.offset}"))

            # Size column
            self._table.setItem(row, 1, QTableWidgetItem(str(f.size)))

            # Name column
            name_item = QTableWidgetItem(f.name)
            if f.field_type == "pointer":
                name_item.setForeground(QColor(100, 200, 255))
            self._table.setItem(row, 2, name_item)

            # Type column
            self._table.setItem(row, 3, QTableWidgetItem(f.field_type))

            # Value column
            value_str = self._read_field_value(f, offset_in_data)
            value_item = QTableWidgetItem(value_str)
            value_item.setFont(QFont("Consolas", 9))
            self._table.setItem(row, 4, value_item)

    def _read_field_value(self, f: FieldDef, struct_offset: int) -> str:
        """Read and format a field value from the data buffer."""
        start = struct_offset + f.offset
        end = start + f.size

        if start < 0 or end > len(self._data):
            return "(out of range)"

        raw = self._data[start:end]

        if f.field_type == "string":
            try:
                # Strip trailing nulls
                text = raw.rstrip(b'\x00').decode('ascii', errors='replace')
                return f'"{text}"'
            except Exception:
                return self._hex_bytes(raw)

        if f.field_type == "byte" and f.size == 1:
            val = raw[0]
            if f.bit_fields:
                return self._format_bit_fields(val, f.bit_fields)
            return f"${val:02X} ({val})"

        if f.field_type == "word" and f.size == 2:
            val = raw[0] | (raw[1] << 8)  # little-endian
            return f"${val:04X} ({val})"

        if f.field_type in ("long", "pointer") and f.size >= 3:
            if f.size == 3:
                val = raw[0] | (raw[1] << 8) | (raw[2] << 16)
                return f"${val:06X}"
            elif f.size == 4:
                val = raw[0] | (raw[1] << 8) | (raw[2] << 16) | (raw[3] << 24)
                return f"${val:08X}"

        if f.field_type == "flags" and f.size <= 2:
            val = raw[0] if f.size == 1 else (raw[0] | (raw[1] << 8))
            if f.bit_fields:
                return self._format_bit_fields(val, f.bit_fields)
            return f"${val:0{f.size*2}X}"

        return self._hex_bytes(raw)

    @staticmethod
    def _hex_bytes(data: bytes) -> str:
        return " ".join(f"${b:02X}" for b in data)

    @staticmethod
    def _format_bit_fields(value: int,
                           bit_fields: dict[str, tuple[int, int]]) -> str:
        parts = []
        for name, (start, width) in sorted(bit_fields.items(),
                                            key=lambda x: x[1][0],
                                            reverse=True):
            mask = (1 << width) - 1
            field_val = (value >> start) & mask
            parts.append(f"{name}={field_val}")
        return ", ".join(parts)

    def _on_cell_double_clicked(self, row: int, col: int) -> None:
        """Navigate to pointer address on double-click."""
        if not self._current_struct or self._data is None:
            return

        fields = sorted(self._current_struct.fields,
                        key=lambda x: x.offset)
        if row >= len(fields):
            return

        f = fields[row]
        if f.field_type not in ("pointer", "long"):
            return

        struct_offset = self._current_address - self._base_address
        start = struct_offset + f.offset
        end = start + f.size

        if start < 0 or end > len(self._data):
            return

        raw = self._data[start:end]
        if f.size == 2:
            target = raw[0] | (raw[1] << 8)
        elif f.size == 3:
            target = raw[0] | (raw[1] << 8) | (raw[2] << 16)
        elif f.size == 4:
            target = raw[0] | (raw[1] << 8) | (raw[2] << 16) | (raw[3] << 24)
        else:
            return

        self.address_selected.emit(target)
