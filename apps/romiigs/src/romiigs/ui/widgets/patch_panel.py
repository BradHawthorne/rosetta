"""Patch Panel Widget.

UI for creating, applying, and managing ROM patches.
"""

from pathlib import Path
from typing import Optional

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QTreeWidget, QTreeWidgetItem, QGroupBox, QLineEdit,
    QTextEdit, QFileDialog, QMessageBox, QComboBox,
    QSplitter, QFrame, QProgressBar, QDialog, QFormLayout,
    QDialogButtonBox
)
from PySide6.QtCore import Qt, Signal, Slot
from PySide6.QtGui import QColor, QFont

from ...core.patch_engine import PatchEngine, Patch, PatchRecord, PatchFormat
from ...core.rom_file import RomFile
from romiigs.ui.themes import ThemeManager, ThemeColors


class PatchMetadataDialog(QDialog):
    """Dialog for editing patch metadata."""

    def __init__(self, patch: Patch, parent=None):
        super().__init__(parent)
        self.patch = patch
        self.setWindowTitle("Patch Metadata")
        self.setMinimumWidth(400)
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)

        form = QFormLayout()

        self.name_edit = QLineEdit(self.patch.name)
        form.addRow("Name:", self.name_edit)

        self.author_edit = QLineEdit(self.patch.author)
        form.addRow("Author:", self.author_edit)

        self.version_edit = QLineEdit(self.patch.version)
        form.addRow("Version:", self.version_edit)

        self.description_edit = QTextEdit()
        self.description_edit.setPlainText(self.patch.description)
        self.description_edit.setMaximumHeight(100)
        form.addRow("Description:", self.description_edit)

        layout.addLayout(form)

        buttons = QDialogButtonBox(
            QDialogButtonBox.Ok | QDialogButtonBox.Cancel
        )
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def get_metadata(self) -> dict:
        return {
            "name": self.name_edit.text(),
            "author": self.author_edit.text(),
            "version": self.version_edit.text(),
            "description": self.description_edit.toPlainText(),
        }


class PatchPanel(QWidget):
    """Panel for managing ROM patches."""

    # Signals
    patch_applied = Signal(bytes)  # Emits patched ROM data
    address_selected = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._rom: Optional[RomFile] = None
        self._patch: Optional[Patch] = None
        self._engine = PatchEngine()
        self._modified_data: Optional[bytes] = None

        self._setup_ui()
        ThemeManager.instance().theme_changed.connect(self._apply_theme)
        self._apply_theme()

    def _apply_theme(self) -> None:
        theme = ThemeManager.instance().colors
        self.apply_btn.setStyleSheet(
            f"QPushButton {{ background: {theme.success}; }}"
        )
        self.name_label.setStyleSheet(f"color: {theme.link};")
        self.stats_label.setStyleSheet(f"color: {theme.muted_foreground};")
        self.description_label.setStyleSheet(f"color: {theme.foreground};")
        self.records_tree.setStyleSheet(f"""
            QTreeWidget {{
                background: {theme.card_background};
                color: {theme.foreground};
                border: 1px solid {theme.border};
            }}
            QTreeWidget::item:selected {{
                background: {theme.accent};
            }}
            QHeaderView::section {{
                background: {theme.secondary_background};
                color: {theme.muted_foreground};
                border: none;
                padding: 6px;
            }}
        """)
        self.report_text.setStyleSheet(f"""
            QTextEdit {{
                background: {theme.card_background};
                color: {theme.foreground};
                border: 1px solid {theme.border};
            }}
        """)
        # Re-color records if any are displayed.
        if self._patch is not None:
            self._update_display()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)
        layout.setSpacing(8)

        # Toolbar
        toolbar = QHBoxLayout()

        self.create_btn = QPushButton("Create Patch")
        self.create_btn.setToolTip("Create patch from original and modified ROM")
        self.create_btn.clicked.connect(self._on_create_patch)
        toolbar.addWidget(self.create_btn)

        self.load_btn = QPushButton("Load Patch")
        self.load_btn.setToolTip("Load a patch file from disk")
        self.load_btn.clicked.connect(self._on_load_patch)
        toolbar.addWidget(self.load_btn)

        self.save_btn = QPushButton("Save Patch")
        self.save_btn.setEnabled(False)
        self.save_btn.setToolTip("Save current patch to file")
        self.save_btn.clicked.connect(self._on_save_patch)
        toolbar.addWidget(self.save_btn)

        toolbar.addStretch()

        self.apply_btn = QPushButton("Apply Patch")
        self.apply_btn.setEnabled(False)
        self.apply_btn.setToolTip("Apply patch to the current ROM")
        self.apply_btn.clicked.connect(self._on_apply_patch)
        toolbar.addWidget(self.apply_btn)

        layout.addLayout(toolbar)

        # Main splitter
        splitter = QSplitter(Qt.Vertical)
        layout.addWidget(splitter)

        # Patch info group
        info_group = QGroupBox("Patch Information")
        info_layout = QVBoxLayout(info_group)

        # Summary row
        summary_layout = QHBoxLayout()

        self.name_label = QLabel("No patch loaded")
        self.name_label.setFont(QFont("Segoe UI", 11, QFont.Bold))
        summary_layout.addWidget(self.name_label)

        summary_layout.addStretch()

        self.edit_meta_btn = QPushButton("Edit")
        self.edit_meta_btn.setToolTip("Edit patch metadata and description")
        self.edit_meta_btn.setEnabled(False)
        self.edit_meta_btn.clicked.connect(self._on_edit_metadata)
        summary_layout.addWidget(self.edit_meta_btn)

        info_layout.addLayout(summary_layout)

        # Stats
        self.stats_label = QLabel("")
        info_layout.addWidget(self.stats_label)

        # Description
        self.description_label = QLabel("")
        self.description_label.setWordWrap(True)
        info_layout.addWidget(self.description_label)

        splitter.addWidget(info_group)

        # Records list
        records_group = QGroupBox("Patch Records")
        records_layout = QVBoxLayout(records_group)

        self.records_tree = QTreeWidget()
        self.records_tree.setHeaderLabels(["Offset", "Size", "Description", "Data Preview"])
        self.records_tree.setColumnWidth(0, 100)
        self.records_tree.setColumnWidth(1, 80)
        self.records_tree.setColumnWidth(2, 200)
        self.records_tree.itemDoubleClicked.connect(self._on_record_double_clicked)
        records_layout.addWidget(self.records_tree)

        splitter.addWidget(records_group)

        # Report area
        report_group = QGroupBox("Patch Report")
        report_layout = QVBoxLayout(report_group)

        self.report_text = QTextEdit()
        self.report_text.setReadOnly(True)
        self.report_text.setFont(QFont("Consolas", 9))
        report_layout.addWidget(self.report_text)

        splitter.addWidget(report_group)

        splitter.setSizes([120, 200, 180])

    def set_rom(self, rom: RomFile):
        """Set the current ROM."""
        self._rom = rom

    def set_modified_data(self, data: bytes):
        """Set modified ROM data for patch creation."""
        self._modified_data = data

    def _on_create_patch(self):
        """Create a patch from two ROM files."""
        if not self._rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM first.")
            return

        # Ask for modified ROM file
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Select Modified ROM",
            "",
            "ROM Files (*.bin *.rom);;All Files (*)"
        )

        if not path:
            return

        try:
            modified_data = Path(path).read_bytes()
            original_data = bytes(self._rom.data)

            # Show metadata dialog
            temp_patch = Patch(name=f"Patch for {Path(path).stem}")
            dialog = PatchMetadataDialog(temp_patch, self)

            if dialog.exec() == QDialog.Accepted:
                metadata = dialog.get_metadata()

                self._patch = self._engine.create_patch(
                    original_data,
                    modified_data,
                    name=metadata["name"],
                    description=metadata["description"],
                    author=metadata["author"],
                )
                self._patch.version = metadata["version"]
                self._patch.source_rom_name = self._rom.rom_name
                self._patch.target_rom_name = Path(path).name

                self._update_display()
                self.save_btn.setEnabled(True)
                self.apply_btn.setEnabled(True)
                self.edit_meta_btn.setEnabled(True)

                QMessageBox.information(
                    self, "Patch Created",
                    f"Created patch with {self._patch.record_count} records, "
                    f"{self._patch.total_bytes_changed:,} bytes changed."
                )

        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to create patch:\n{e}")

    def _on_load_patch(self):
        """Load a patch file."""
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Load Patch",
            "",
            "Patch Files (*.ips *.json);;IPS Patches (*.ips);;JSON Patches (*.json);;All Files (*)"
        )

        if not path:
            return

        try:
            self._patch = self._engine.load_patch(Path(path))
            self._update_display()
            self.save_btn.setEnabled(True)
            self.apply_btn.setEnabled(True)
            self.edit_meta_btn.setEnabled(True)

        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to load patch:\n{e}")

    def _on_save_patch(self):
        """Save the current patch."""
        if not self._patch:
            return

        path, filter_used = QFileDialog.getSaveFileName(
            self,
            "Save Patch",
            f"{self._patch.name}.json",
            "JSON Patches (*.json);;IPS Patches (*.ips);;All Files (*)"
        )

        if not path:
            return

        try:
            self._engine.save_patch(self._patch, Path(path))
            QMessageBox.information(self, "Saved", f"Patch saved to:\n{path}")

        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to save patch:\n{e}")

    def _on_apply_patch(self):
        """Apply the patch to current ROM."""
        if not self._patch or not self._rom:
            return

        try:
            original_data = bytes(self._rom.data)
            patched_data = self._engine.apply_patch(
                original_data,
                self._patch,
                verify=False  # Don't verify since we may have a different ROM
            )

            # Ask what to do with patched data
            result = QMessageBox.question(
                self,
                "Patch Applied",
                f"Patch applied successfully.\n\n"
                f"Original size: {len(original_data):,} bytes\n"
                f"Patched size: {len(patched_data):,} bytes\n\n"
                f"Save patched ROM to file?",
                QMessageBox.Yes | QMessageBox.No
            )

            if result == QMessageBox.Yes:
                save_path, _ = QFileDialog.getSaveFileName(
                    self,
                    "Save Patched ROM",
                    "",
                    "ROM Files (*.bin *.rom);;All Files (*)"
                )
                if save_path:
                    Path(save_path).write_bytes(patched_data)
                    QMessageBox.information(
                        self, "Saved",
                        f"Patched ROM saved to:\n{save_path}"
                    )

            # Emit signal with patched data
            self.patch_applied.emit(patched_data)

        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to apply patch:\n{e}")

    def _on_edit_metadata(self):
        """Edit patch metadata."""
        if not self._patch:
            return

        dialog = PatchMetadataDialog(self._patch, self)
        if dialog.exec() == QDialog.Accepted:
            metadata = dialog.get_metadata()
            self._patch.name = metadata["name"]
            self._patch.author = metadata["author"]
            self._patch.version = metadata["version"]
            self._patch.description = metadata["description"]
            self._update_display()

    def _on_record_double_clicked(self, item: QTreeWidgetItem, column: int):
        """Navigate to record offset on double-click."""
        offset = item.data(0, Qt.UserRole)
        if offset is not None:
            self.address_selected.emit(offset)

    def _update_display(self):
        """Update the display with current patch."""
        if not self._patch:
            self.name_label.setText("No patch loaded")
            self.stats_label.setText("")
            self.description_label.setText("")
            self.records_tree.clear()
            self.report_text.clear()
            return

        # Update info
        self.name_label.setText(self._patch.name)
        self.stats_label.setText(
            f"Version: {self._patch.version} | "
            f"Author: {self._patch.author or 'Unknown'} | "
            f"Records: {self._patch.record_count} | "
            f"Changed: {self._patch.total_bytes_changed:,} bytes"
        )
        self.description_label.setText(self._patch.description or "No description")

        # Populate records tree
        self.records_tree.clear()
        for record in self._patch.records:
            preview = record.patched_data[:16].hex()
            if len(record.patched_data) > 16:
                preview += "..."

            item = QTreeWidgetItem([
                f"${record.offset:06X}",
                f"{record.size} bytes",
                record.description or "-",
                preview,
            ])
            item.setData(0, Qt.UserRole, record.offset)

            # Color by size using theme roles so Ctrl+T tracks it.
            theme = ThemeManager.instance().colors
            if record.size > 1000:
                item.setForeground(1, QColor(theme.error))
            elif record.size > 100:
                item.setForeground(1, QColor(theme.diff_modified))
            else:
                item.setForeground(1, QColor(theme.success))

            self.records_tree.addTopLevelItem(item)

        # Generate report
        report = self._engine.generate_report(self._patch)
        self.report_text.setPlainText(report)

    def get_patch(self) -> Optional[Patch]:
        """Get the current patch."""
        return self._patch
