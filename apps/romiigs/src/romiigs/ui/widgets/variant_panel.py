"""ROM Variant Panel Widget.

UI for creating, editing, and building custom ROM variants.
"""

from pathlib import Path
from typing import Optional, List

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QTreeWidget, QTreeWidgetItem, QGroupBox, QLineEdit,
    QTextEdit, QFileDialog, QMessageBox, QComboBox,
    QSplitter, QCheckBox, QSpinBox, QDialog, QFormLayout,
    QDialogButtonBox, QTabWidget, QListWidget, QListWidgetItem
)
from PySide6.QtCore import Qt, Signal, Slot
from PySide6.QtGui import QColor, QFont

from ...core.rom_variant import (
    RomVariant, ComponentSelection, BankConfig, VariantType,
    VariantBuilder, get_template, VARIANT_TEMPLATES
)
from ...core.rom_file import RomFile
from romiigs.ui.themes import ThemeManager, ThemeColors


class ComponentEditDialog(QDialog):
    """Dialog for editing a component selection."""

    def __init__(self, comp: ComponentSelection, parent=None):
        super().__init__(parent)
        self.comp = comp
        self.setWindowTitle(f"Edit Component: {comp.name}")
        self.setMinimumWidth(400)
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        form = QFormLayout()

        self.name_edit = QLineEdit(self.comp.name)
        form.addRow("Name:", self.name_edit)

        self.source_edit = QLineEdit(f"${self.comp.source_address:06X}")
        form.addRow("Source Address:", self.source_edit)

        self.target_edit = QLineEdit(f"${self.comp.target_address:06X}")
        form.addRow("Target Address:", self.target_edit)

        self.size_spin = QSpinBox()
        self.size_spin.setRange(1, 0x100000)
        self.size_spin.setValue(self.comp.size)
        form.addRow("Size (bytes):", self.size_spin)

        self.enabled_cb = QCheckBox()
        self.enabled_cb.setChecked(self.comp.enabled)
        form.addRow("Enabled:", self.enabled_cb)

        self.required_cb = QCheckBox()
        self.required_cb.setChecked(self.comp.required)
        form.addRow("Required:", self.required_cb)

        self.desc_edit = QLineEdit(self.comp.description)
        form.addRow("Description:", self.desc_edit)

        layout.addLayout(form)

        buttons = QDialogButtonBox(
            QDialogButtonBox.Ok | QDialogButtonBox.Cancel
        )
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def get_component(self) -> ComponentSelection:
        def parse_addr(text):
            text = text.strip()
            if text.startswith("$"):
                return int(text[1:], 16)
            elif text.startswith("0x"):
                return int(text, 16)
            return int(text)

        return ComponentSelection(
            name=self.name_edit.text(),
            source_address=parse_addr(self.source_edit.text()),
            target_address=parse_addr(self.target_edit.text()),
            size=self.size_spin.value(),
            enabled=self.enabled_cb.isChecked(),
            required=self.required_cb.isChecked(),
            description=self.desc_edit.text(),
            source_bank=parse_addr(self.source_edit.text()) >> 16,
            target_bank=parse_addr(self.target_edit.text()) >> 16,
        )


class VariantPanel(QWidget):
    """Panel for managing ROM variants."""

    # Signals
    variant_built = Signal(bytes, str)  # ROM data, name
    address_selected = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._rom: Optional[RomFile] = None
        self._variant: Optional[RomVariant] = None

        self._setup_ui()
        ThemeManager.instance().theme_changed.connect(self._apply_theme)
        self._apply_theme()

    def _apply_theme(self) -> None:
        theme = ThemeManager.instance().colors
        if hasattr(self, "build_btn"):
            self.build_btn.setStyleSheet(
                f"QPushButton {{ background: {theme.success}; }}"
            )
        # Re-populate the component tree so foreground colors for
        # required/disabled rows track the theme.
        if self._variant is not None and hasattr(self, "comp_tree"):
            self._update_components()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)
        layout.setSpacing(8)

        # Toolbar
        toolbar = QHBoxLayout()

        self.new_btn = QPushButton("New")
        self.new_btn.setToolTip("Create new ROM variant")
        self.new_btn.clicked.connect(self._on_new_variant)
        toolbar.addWidget(self.new_btn)

        self.template_combo = QComboBox()
        self.template_combo.setToolTip("Select a template for new variant")
        self.template_combo.addItem("From Template...")
        for name in VARIANT_TEMPLATES:
            self.template_combo.addItem(name.title())
        self.template_combo.currentIndexChanged.connect(self._on_template_selected)
        toolbar.addWidget(self.template_combo)

        self.load_btn = QPushButton("Load")
        self.load_btn.setToolTip("Load variant configuration from file")
        self.load_btn.clicked.connect(self._on_load_variant)
        toolbar.addWidget(self.load_btn)

        self.save_btn = QPushButton("Save")
        self.save_btn.setToolTip("Save current variant configuration")
        self.save_btn.setEnabled(False)
        self.save_btn.clicked.connect(self._on_save_variant)
        toolbar.addWidget(self.save_btn)

        toolbar.addStretch()

        self.build_btn = QPushButton("Build ROM")
        self.build_btn.setToolTip("Build ROM with current variant")
        self.build_btn.setEnabled(False)
        self.build_btn.clicked.connect(self._on_build_variant)
        toolbar.addWidget(self.build_btn)

        layout.addLayout(toolbar)

        # Tabs for variant configuration
        tabs = QTabWidget()
        layout.addWidget(tabs)

        # Info tab
        info_widget = QWidget()
        info_layout = QVBoxLayout(info_widget)

        info_form = QFormLayout()

        self.name_edit = QLineEdit()
        self.name_edit.textChanged.connect(self._on_info_changed)
        info_form.addRow("Name:", self.name_edit)

        self.author_edit = QLineEdit()
        self.author_edit.textChanged.connect(self._on_info_changed)
        info_form.addRow("Author:", self.author_edit)

        self.version_edit = QLineEdit()
        self.version_edit.textChanged.connect(self._on_info_changed)
        info_form.addRow("Version:", self.version_edit)

        self.type_combo = QComboBox()
        for vt in VariantType:
            self.type_combo.addItem(vt.name)
        self.type_combo.currentTextChanged.connect(self._on_info_changed)
        info_form.addRow("Type:", self.type_combo)

        info_layout.addLayout(info_form)

        self.desc_edit = QTextEdit()
        self.desc_edit.setMaximumHeight(80)
        self.desc_edit.textChanged.connect(self._on_info_changed)
        info_layout.addWidget(QLabel("Description:"))
        info_layout.addWidget(self.desc_edit)

        info_layout.addStretch()
        tabs.addTab(info_widget, "Info")

        # Components tab
        comp_widget = QWidget()
        comp_layout = QVBoxLayout(comp_widget)

        comp_toolbar = QHBoxLayout()
        self.add_comp_btn = QPushButton("Add")
        self.add_comp_btn.setToolTip("Add component to variant")
        self.add_comp_btn.clicked.connect(self._on_add_component)
        comp_toolbar.addWidget(self.add_comp_btn)

        self.edit_comp_btn = QPushButton("Edit")
        self.edit_comp_btn.setToolTip("Edit selected component")
        self.edit_comp_btn.clicked.connect(self._on_edit_component)
        comp_toolbar.addWidget(self.edit_comp_btn)

        self.remove_comp_btn = QPushButton("Remove")
        self.remove_comp_btn.setToolTip("Remove selected component")
        self.remove_comp_btn.clicked.connect(self._on_remove_component)
        comp_toolbar.addWidget(self.remove_comp_btn)

        comp_toolbar.addStretch()

        self.import_btn = QPushButton("Import from ROM")
        self.import_btn.setToolTip("Import components from loaded ROM")
        self.import_btn.clicked.connect(self._on_import_components)
        comp_toolbar.addWidget(self.import_btn)

        comp_layout.addLayout(comp_toolbar)

        self.comp_tree = QTreeWidget()
        self.comp_tree.setHeaderLabels(["Enabled", "Name", "Source", "Target", "Size"])
        self.comp_tree.setColumnWidth(0, 60)
        self.comp_tree.setColumnWidth(1, 150)
        self.comp_tree.setColumnWidth(2, 100)
        self.comp_tree.setColumnWidth(3, 100)
        self.comp_tree.itemDoubleClicked.connect(self._on_edit_component)
        self.comp_tree.itemChanged.connect(self._on_comp_item_changed)
        self._setup_tree_style(self.comp_tree)
        comp_layout.addWidget(self.comp_tree)

        tabs.addTab(comp_widget, "Components")

        # Banks tab
        banks_widget = QWidget()
        banks_layout = QVBoxLayout(banks_widget)

        self.banks_list = QListWidget()
        self.banks_list.itemChanged.connect(self._on_bank_changed)
        banks_layout.addWidget(self.banks_list)

        tabs.addTab(banks_widget, "Banks")

        # Validation tab
        valid_widget = QWidget()
        valid_layout = QVBoxLayout(valid_widget)

        self.validate_btn = QPushButton("Validate Configuration")
        self.validate_btn.setToolTip("Validate variant configuration for errors")
        self.validate_btn.clicked.connect(self._on_validate)
        valid_layout.addWidget(self.validate_btn)

        self.issues_text = QTextEdit()
        self.issues_text.setReadOnly(True)
        self.issues_text.setFont(QFont("Consolas", 10))
        self._setup_text_style(self.issues_text)
        valid_layout.addWidget(self.issues_text)

        tabs.addTab(valid_widget, "Validate")

    def _setup_tree_style(self, tree):
        # Styling is delegated to the application-wide stylesheet
        # generated by ThemeManager.generate_stylesheet, which handles
        # QTreeWidget, item:selected, and QHeaderView::section uniformly.
        pass

    def _setup_text_style(self, text):
        # Same — rely on the theme stylesheet for QTextEdit.
        pass

    def set_rom(self, rom: RomFile):
        """Set the source ROM."""
        self._rom = rom

    def _on_new_variant(self):
        """Create a new empty variant."""
        self._variant = RomVariant(name="New Variant")
        self._update_display()
        self._enable_editing(True)

    def _on_template_selected(self, index: int):
        """Load a template."""
        if index == 0:
            return

        template_name = list(VARIANT_TEMPLATES.keys())[index - 1]
        self._variant = get_template(template_name)
        self._update_display()
        self._enable_editing(True)
        self.template_combo.setCurrentIndex(0)

    def _on_load_variant(self):
        """Load variant from file."""
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Load Variant",
            "",
            "JSON Files (*.json);;All Files (*)"
        )
        if not path:
            return

        try:
            self._variant = RomVariant.load(Path(path))
            self._update_display()
            self._enable_editing(True)
        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to load variant:\n{e}")

    def _on_save_variant(self):
        """Save variant to file."""
        if not self._variant:
            return

        self._sync_from_ui()

        path, _ = QFileDialog.getSaveFileName(
            self,
            "Save Variant",
            f"{self._variant.name}.json",
            "JSON Files (*.json);;All Files (*)"
        )
        if not path:
            return

        try:
            self._variant.save(Path(path))
            QMessageBox.information(self, "Saved", f"Variant saved to:\n{path}")
        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to save variant:\n{e}")

    def _on_build_variant(self):
        """Build ROM from variant."""
        if not self._variant or not self._rom:
            QMessageBox.warning(self, "Error", "No variant or ROM loaded.")
            return

        self._sync_from_ui()

        # Validate first
        issues = self._variant.validate()
        if issues:
            result = QMessageBox.warning(
                self,
                "Validation Issues",
                f"The variant has {len(issues)} issue(s):\n\n" +
                "\n".join(issues[:5]) +
                ("\n..." if len(issues) > 5 else "") +
                "\n\nBuild anyway?",
                QMessageBox.Yes | QMessageBox.No
            )
            if result != QMessageBox.Yes:
                return

        try:
            builder = VariantBuilder(
                bytes(self._rom.data),
                self._rom.base_address
            )
            rom_data = builder.build(self._variant)

            # Ask to save
            path, _ = QFileDialog.getSaveFileName(
                self,
                "Save Built ROM",
                f"{self._variant.name}.bin",
                "ROM Files (*.bin *.rom);;All Files (*)"
            )
            if path:
                Path(path).write_bytes(rom_data)
                QMessageBox.information(
                    self, "Built",
                    f"ROM built successfully:\n{path}\n\n"
                    f"Size: {len(rom_data):,} bytes"
                )
                self.variant_built.emit(rom_data, self._variant.name)

        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to build ROM:\n{e}")

    def _on_info_changed(self):
        """Handle info field changes - sync UI to variant object."""
        if not self._variant:
            return

        # Sync basic info fields
        self._variant.name = self.name_edit.text()
        self._variant.author = self.author_edit.text()
        self._variant.version = self.version_edit.text()
        self._variant.description = self.desc_edit.toPlainText()

        # Sync variant type
        type_text = self.type_combo.currentText()
        try:
            self._variant.variant_type = VariantType[type_text]
        except KeyError:
            pass  # Keep existing type if invalid

        # Mark as modified (could emit signal for dirty state tracking)
        self._update_status("Modified")

    def _on_add_component(self):
        """Add a new component."""
        if not self._variant:
            return

        comp = ComponentSelection(
            name="New Component",
            source_address=0xFF0000,
            target_address=0xFF0000,
            size=256,
        )

        dialog = ComponentEditDialog(comp, self)
        if dialog.exec() == QDialog.Accepted:
            self._variant.add_component(dialog.get_component())
            self._update_components()

    def _on_edit_component(self):
        """Edit selected component."""
        if not self._variant:
            return

        item = self.comp_tree.currentItem()
        if not item:
            return

        idx = item.data(0, Qt.UserRole)
        if idx is None or idx >= len(self._variant.components):
            return

        comp = self._variant.components[idx]
        dialog = ComponentEditDialog(comp, self)
        if dialog.exec() == QDialog.Accepted:
            self._variant.components[idx] = dialog.get_component()
            self._update_components()

    def _on_remove_component(self):
        """Remove selected component."""
        if not self._variant:
            return

        item = self.comp_tree.currentItem()
        if not item:
            return

        idx = item.data(0, Qt.UserRole)
        if idx is not None and idx < len(self._variant.components):
            del self._variant.components[idx]
            self._update_components()

    def _on_import_components(self):
        """Import components from current ROM."""
        if not self._rom or not self._variant:
            QMessageBox.warning(self, "Error", "No ROM or variant loaded.")
            return

        # Import ROM components
        for comp in self._rom.components:
            selection = ComponentSelection(
                name=comp.name,
                source_address=comp.address,
                target_address=comp.address,
                size=comp.size,
                description=comp.description or "",
                source_bank=(comp.address >> 16) & 0xFF,
                target_bank=(comp.address >> 16) & 0xFF,
            )
            self._variant.add_component(selection)

        self._update_components()
        QMessageBox.information(
            self, "Imported",
            f"Imported {len(self._rom.components)} components from ROM."
        )

    def _on_comp_item_changed(self, item: QTreeWidgetItem, column: int):
        """Handle component checkbox change."""
        if column != 0 or not self._variant:
            return

        idx = item.data(0, Qt.UserRole)
        if idx is not None and idx < len(self._variant.components):
            self._variant.components[idx].enabled = (
                item.checkState(0) == Qt.Checked
            )

    def _on_bank_changed(self, item: QListWidgetItem):
        """Handle bank checkbox change."""
        if not self._variant:
            return

        bank_id = item.data(Qt.UserRole)
        bank = self._variant.get_bank(bank_id)
        if bank:
            bank.enabled = item.checkState() == Qt.Checked

    def _on_validate(self):
        """Validate variant configuration."""
        if not self._variant:
            self.issues_text.setPlainText("No variant loaded.")
            return

        self._sync_from_ui()
        issues = self._variant.validate()

        if not issues:
            self.issues_text.setPlainText("No issues found. Configuration is valid.")
        else:
            self.issues_text.setPlainText(
                f"Found {len(issues)} issue(s):\n\n" +
                "\n".join(f"• {issue}" for issue in issues)
            )

    def _sync_from_ui(self):
        """Sync variant from UI fields."""
        if not self._variant:
            return

        self._variant.name = self.name_edit.text()
        self._variant.author = self.author_edit.text()
        self._variant.version = self.version_edit.text()
        self._variant.description = self.desc_edit.toPlainText()
        self._variant.variant_type = VariantType[self.type_combo.currentText()]

    def _update_display(self):
        """Update UI from variant."""
        if not self._variant:
            return

        self.name_edit.setText(self._variant.name)
        self.author_edit.setText(self._variant.author)
        self.version_edit.setText(self._variant.version)
        self.desc_edit.setPlainText(self._variant.description)

        idx = self.type_combo.findText(self._variant.variant_type.name)
        if idx >= 0:
            self.type_combo.setCurrentIndex(idx)

        self._update_components()
        self._update_banks()

    def _update_components(self):
        """Update components tree."""
        self.comp_tree.clear()
        if not self._variant:
            return

        for i, comp in enumerate(self._variant.components):
            item = QTreeWidgetItem([
                "",
                comp.name,
                f"${comp.source_address:06X}",
                f"${comp.target_address:06X}",
                f"{comp.size:,}",
            ])
            item.setData(0, Qt.UserRole, i)
            item.setCheckState(0, Qt.Checked if comp.enabled else Qt.Unchecked)

            theme = ThemeManager.instance().colors
            if comp.required:
                item.setForeground(1, QColor(theme.warning))
            elif not comp.enabled:
                item.setForeground(1, QColor(theme.muted_foreground))

            self.comp_tree.addTopLevelItem(item)

    def _update_banks(self):
        """Update banks list."""
        self.banks_list.clear()
        if not self._variant:
            return

        for bank in self._variant.banks:
            item = QListWidgetItem(
                f"Bank ${bank.bank_id:02X} - {bank.size // 1024}KB @ ${bank.base_address:06X}"
            )
            item.setData(Qt.UserRole, bank.bank_id)
            item.setFlags(item.flags() | Qt.ItemIsUserCheckable)
            item.setCheckState(Qt.Checked if bank.enabled else Qt.Unchecked)
            self.banks_list.addItem(item)

    def _enable_editing(self, enabled: bool):
        """Enable/disable editing controls."""
        self.save_btn.setEnabled(enabled)
        self.build_btn.setEnabled(enabled and self._rom is not None)

    def get_variant(self) -> Optional[RomVariant]:
        """Get the current variant."""
        return self._variant
