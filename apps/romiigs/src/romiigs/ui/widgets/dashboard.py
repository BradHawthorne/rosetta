"""Dashboard Widget showing ROM statistics and information."""

from typing import Optional

from PySide6.QtWidgets import (
    QWidget, QHBoxLayout, QVBoxLayout, QGroupBox, QGridLayout, QLabel
)
from PySide6.QtGui import QFont

from ...core import RomFile, BankId


class DashboardWidget(QWidget):
    """Dashboard showing ROM statistics and information."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self._setup_ui()
        self.rom: Optional[RomFile] = None

    def _setup_ui(self):
        layout = QHBoxLayout(self)
        layout.setContentsMargins(5, 5, 5, 5)

        # ROM Info group
        info_group = QGroupBox("ROM Info")
        info_layout = QGridLayout(info_group)

        self.lbl_type = QLabel("-")
        self.lbl_size = QLabel("-")
        self.lbl_checksum = QLabel("-")
        self.lbl_modified = QLabel("No")

        info_layout.addWidget(QLabel("Type:"), 0, 0)
        info_layout.addWidget(self.lbl_type, 0, 1)
        info_layout.addWidget(QLabel("Size:"), 1, 0)
        info_layout.addWidget(self.lbl_size, 1, 1)
        info_layout.addWidget(QLabel("Checksum:"), 2, 0)
        info_layout.addWidget(self.lbl_checksum, 2, 1)
        info_layout.addWidget(QLabel("Modified:"), 3, 0)
        info_layout.addWidget(self.lbl_modified, 3, 1)

        layout.addWidget(info_group)

        # Banks group
        banks_group = QGroupBox("Banks")
        banks_layout = QVBoxLayout(banks_group)

        self.bank_labels = {}
        for bank_id in [BankId.FC, BankId.FD, BankId.FE, BankId.FF]:
            lbl = QLabel(f"${bank_id.value:02X}: -")
            lbl.setFont(QFont("Consolas", 9))
            self.bank_labels[bank_id] = lbl
            banks_layout.addWidget(lbl)

        layout.addWidget(banks_group)

        # Components group
        comp_group = QGroupBox("Components")
        comp_layout = QVBoxLayout(comp_group)

        self.lbl_components = QLabel("-")
        self.lbl_vectors = QLabel("-")

        comp_layout.addWidget(QLabel("Detected:"))
        comp_layout.addWidget(self.lbl_components)
        comp_layout.addWidget(QLabel("Reset Vector:"))
        comp_layout.addWidget(self.lbl_vectors)

        layout.addWidget(comp_group)

        # ROM5 Packed group (hidden by default)
        self.rom5_group = QGroupBox("ROM5 Packed")
        rom5_layout = QGridLayout(self.rom5_group)

        self.lbl_tier1 = QLabel("-")
        self.lbl_tier2 = QLabel("-")
        self.lbl_ram_req = QLabel("-")
        self.lbl_tools = QLabel("-")

        rom5_layout.addWidget(QLabel("Tier 1:"), 0, 0)
        rom5_layout.addWidget(self.lbl_tier1, 0, 1)
        rom5_layout.addWidget(QLabel("Tier 2:"), 1, 0)
        rom5_layout.addWidget(self.lbl_tier2, 1, 1)
        rom5_layout.addWidget(QLabel("RAM Req:"), 2, 0)
        rom5_layout.addWidget(self.lbl_ram_req, 2, 1)
        rom5_layout.addWidget(QLabel("Tools:"), 3, 0)
        rom5_layout.addWidget(self.lbl_tools, 3, 1)

        self.rom5_group.setVisible(False)
        layout.addWidget(self.rom5_group)

        layout.addStretch()

    def set_rom(self, rom: Optional[RomFile]) -> None:
        """Update dashboard with ROM information."""
        self.rom = rom

        if not rom:
            self.lbl_type.setText("-")
            self.lbl_size.setText("-")
            self.lbl_checksum.setText("-")
            self.lbl_modified.setText("No")
            self.lbl_components.setText("-")
            self.lbl_vectors.setText("-")
            for lbl in self.bank_labels.values():
                lbl.setText("-")
            self.rom5_group.setVisible(False)
            return

        self.lbl_type.setText(rom.rom_name)
        self.lbl_size.setText(f"{rom.size_kb}KB")
        self.lbl_checksum.setText(rom.checksum)
        self.lbl_modified.setText("Yes" if rom.modified else "No")

        # Update bank info
        for bank_id, lbl in self.bank_labels.items():
            if bank_id in rom.banks:
                bank = rom.banks[bank_id]
                lbl.setText(f"${bank_id.value:02X}: {bank.checksum()}")
            else:
                lbl.setText(f"${bank_id.value:02X}: N/A")

        # Components
        self.lbl_components.setText(f"{len(rom.components)} detected")

        # Vectors
        vectors = rom.get_vectors()
        self.lbl_vectors.setText(f"${vectors.emu_reset:04X}")

        # ROM5 specific info
        if rom.is_rom5_packed() and rom.rom5_metadata:
            meta = rom.rom5_metadata
            self.rom5_group.setVisible(True)

            tier1_size = meta.tier1_size if meta.tier1_size else "?"
            self.lbl_tier1.setText(f"{tier1_size:,} bytes" if isinstance(tier1_size, int) else str(tier1_size))

            tier2_size = meta.tier2_blob_size if meta.tier2_blob_size else "?"
            self.lbl_tier2.setText(f"{tier2_size:,} bytes" if isinstance(tier2_size, int) else str(tier2_size))

            # RAM requirement not stored directly, estimate from directory
            if meta.tool_entries:
                ram_req = sum(e.decompressed_size for e in meta.tool_entries)
                self.lbl_ram_req.setText(f"{ram_req:,} bytes")
                self.lbl_tools.setText(f"{len(meta.tool_entries)} compressed")
            else:
                self.lbl_ram_req.setText("-")
                self.lbl_tools.setText("-")
        else:
            self.rom5_group.setVisible(False)
