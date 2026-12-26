"""OpenROM-GS Export Panel for ROM Explorer.

Provides a UI for:
- Exporting ROM images for OpenROM-GS hardware
- Generating OpenROM-GS configuration files
- Managing OpenROM-GS project integration
- Build command generation
"""

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QProgressBar, QGroupBox, QComboBox, QLineEdit, QTextEdit,
    QFileDialog, QMessageBox, QFormLayout, QCheckBox, QSpinBox,
    QFrame, QScrollArea
)
from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QFont, QColor, QPalette

from pathlib import Path
from typing import Optional

from ...core.openrom_gs import (
    ChipType, ChipSetType, OpenRomExporter, OpenRomGsProject,
    find_openrom_gs_project, ExportResult
)
from ...core.rom_file import RomFile, RomType
from ...core.rom_packer import PackedRomLayout
from romiigs.ui.themes import ThemeAwareMixin, ThemeColors


class OpenRomPanel(ThemeAwareMixin, QWidget):
    """Panel for OpenROM-GS integration and export."""

    # Signals
    export_complete = Signal(str, str)  # rom_path, config_path
    project_configured = Signal(str)  # project_path

    def __init__(self, parent: Optional[QWidget] = None):
        super().__init__(parent)
        self._rom_file: Optional[RomFile] = None
        self._packed_layout: Optional[PackedRomLayout] = None
        self._exporter = OpenRomExporter()
        self._project: Optional[OpenRomGsProject] = None
        # Current semantic role for the status label.  One of:
        # "muted" (no project), "success" (ready), "info" (basic ready).
        self._status_role: str = "muted"

        self._setup_ui()
        self._detect_project()
        self._subscribe_theme()

    def _apply_theme(self, colors: ThemeColors) -> None:
        """Reapply the status label style from the current semantic role."""
        if not hasattr(self, "lbl_project_status"):
            return
        role_to_color = {
            "muted": colors.muted_foreground,
            "success": colors.success,
            "info": colors.info,
        }
        c = role_to_color.get(self._status_role, colors.muted_foreground)
        self.lbl_project_status.setStyleSheet(f"color: {c};")

    def _set_status_role(self, role: str) -> None:
        """Set the status label's semantic role and restyle."""
        self._status_role = role
        from romiigs.ui.themes import ThemeManager
        self._apply_theme(ThemeManager.instance().colors)

    def _setup_ui(self) -> None:
        """Set up the user interface."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)
        layout.setSpacing(8)

        # Project Configuration
        project_group = QGroupBox("OpenROM-GS Project")
        project_layout = QFormLayout(project_group)

        self.txt_project_path = QLineEdit()
        self.txt_project_path.setPlaceholderText("Path to OpenROM-GS project...")
        self.txt_project_path.setReadOnly(True)

        project_path_layout = QHBoxLayout()
        project_path_layout.addWidget(self.txt_project_path)

        self.btn_browse_project = QPushButton("Browse...")
        self.btn_browse_project.setToolTip("Browse for OpenROM-GS project directory")
        self.btn_browse_project.clicked.connect(self._browse_project)
        project_path_layout.addWidget(self.btn_browse_project)

        self.btn_detect_project = QPushButton("Detect")
        self.btn_detect_project.setToolTip("Auto-detect OpenROM-GS project in default location")
        self.btn_detect_project.clicked.connect(self._detect_project)
        project_path_layout.addWidget(self.btn_detect_project)

        project_layout.addRow("Project:", project_path_layout)

        self.lbl_project_status = QLabel("No project configured")
        project_layout.addRow("Status:", self.lbl_project_status)

        layout.addWidget(project_group)

        # Export Configuration
        export_group = QGroupBox("Export Settings")
        export_layout = QFormLayout(export_group)

        self.txt_export_name = QLineEdit()
        self.txt_export_name.setPlaceholderText("ROM image name (without .bin)")
        export_layout.addRow("Name:", self.txt_export_name)

        self.cmb_chip_type = QComboBox()
        self.cmb_chip_type.addItem("27C010 (128KB)", ChipType.CHIP_27C010)
        self.cmb_chip_type.addItem("27C020 (256KB)", ChipType.CHIP_27C020)
        self.cmb_chip_type.addItem("27C040 (512KB)", ChipType.CHIP_27C040)
        self.cmb_chip_type.addItem("27C080 (1MB)", ChipType.CHIP_27C080)
        export_layout.addRow("Chip Type:", self.cmb_chip_type)

        self.txt_description = QLineEdit()
        self.txt_description.setPlaceholderText("Description for configuration...")
        export_layout.addRow("Description:", self.txt_description)

        self.chk_generate_config = QCheckBox("Generate OpenROM-GS config JSON")
        self.chk_generate_config.setChecked(True)
        export_layout.addRow("", self.chk_generate_config)

        self.chk_copy_to_project = QCheckBox("Copy to OpenROM-GS project")
        self.chk_copy_to_project.setChecked(False)
        self.chk_copy_to_project.setEnabled(False)  # Enabled when project is configured
        export_layout.addRow("", self.chk_copy_to_project)

        layout.addWidget(export_group)

        # ROM Info
        info_group = QGroupBox("Current ROM")
        info_layout = QFormLayout(info_group)

        self.lbl_rom_type = QLabel("-")
        info_layout.addRow("Type:", self.lbl_rom_type)

        self.lbl_rom_size = QLabel("-")
        info_layout.addRow("Size:", self.lbl_rom_size)

        self.lbl_rom_checksum = QLabel("-")
        self.lbl_rom_checksum.setFont(QFont("Consolas", 9))
        info_layout.addRow("Checksum:", self.lbl_rom_checksum)

        self.lbl_suggested_chip = QLabel("-")
        info_layout.addRow("Suggested Chip:", self.lbl_suggested_chip)

        layout.addWidget(info_group)

        # Export Actions
        actions_group = QGroupBox("Export Actions")
        actions_layout = QVBoxLayout(actions_group)

        btn_layout = QHBoxLayout()

        self.btn_export_rom = QPushButton("Export ROM Image")
        self.btn_export_rom.setToolTip("Export current ROM to binary image file")
        self.btn_export_rom.clicked.connect(self._export_rom)
        self.btn_export_rom.setEnabled(False)
        btn_layout.addWidget(self.btn_export_rom)

        self.btn_export_packed = QPushButton("Export Packed ROM")
        self.btn_export_packed.setToolTip("Export packed/compressed ROM variant")
        self.btn_export_packed.clicked.connect(self._export_packed)
        self.btn_export_packed.setEnabled(False)
        btn_layout.addWidget(self.btn_export_packed)

        actions_layout.addLayout(btn_layout)

        btn_layout2 = QHBoxLayout()

        self.btn_show_make_cmd = QPushButton("Show Make Command")
        self.btn_show_make_cmd.setToolTip("Display MPW make command for current build")
        self.btn_show_make_cmd.clicked.connect(self._show_make_command)
        self.btn_show_make_cmd.setEnabled(False)
        btn_layout2.addWidget(self.btn_show_make_cmd)

        self.btn_open_output = QPushButton("Open Output Folder")
        self.btn_open_output.setToolTip("Open output directory in file explorer")
        self.btn_open_output.clicked.connect(self._open_output_folder)
        btn_layout2.addWidget(self.btn_open_output)

        actions_layout.addLayout(btn_layout2)

        layout.addWidget(actions_group)

        # Output / Log
        output_group = QGroupBox("Output")
        output_layout = QVBoxLayout(output_group)

        self.txt_output = QTextEdit()
        self.txt_output.setReadOnly(True)
        self.txt_output.setMaximumHeight(120)
        self.txt_output.setFont(QFont("Consolas", 9))
        output_layout.addWidget(self.txt_output)

        layout.addWidget(output_group)

        # Stretch at bottom
        layout.addStretch()

    def set_rom_file(self, rom_file: Optional[RomFile]) -> None:
        """Set the current ROM file for export."""
        self._rom_file = rom_file
        self._update_rom_info()

    def _rom_name(self) -> str:
        """Human-friendly name for the current ROM.

        ``RomFile`` carries ``rom_name`` (the detected title) and a
        ``path`` rather than a bare ``name`` attribute; prefer the title,
        then the file stem.
        """
        if not self._rom_file:
            return ""
        name = getattr(self._rom_file, "rom_name", "") or ""
        if not name and getattr(self._rom_file, "path", None):
            name = self._rom_file.path.stem
        return name

    def set_packed_layout(self, layout: Optional[PackedRomLayout]) -> None:
        """Set a packed ROM layout for export."""
        self._packed_layout = layout
        self.btn_export_packed.setEnabled(layout is not None)

    def _update_rom_info(self) -> None:
        """Update ROM information display."""
        if not self._rom_file:
            self.lbl_rom_type.setText("-")
            self.lbl_rom_size.setText("-")
            self.lbl_rom_checksum.setText("-")
            self.lbl_suggested_chip.setText("-")
            self.btn_export_rom.setEnabled(False)
            self.btn_show_make_cmd.setEnabled(False)
            return

        self.lbl_rom_type.setText(self._rom_file.rom_type.name)
        self.lbl_rom_size.setText(f"{len(self._rom_file.data):,} bytes ({len(self._rom_file.data) // 1024}KB)")
        self.lbl_rom_checksum.setText(self._rom_file.checksum[:16] + "...")

        chip = ChipType.for_size(len(self._rom_file.data))
        self.lbl_suggested_chip.setText(f"{chip.value} ({chip.size_bytes // 1024}KB)")

        # Auto-select chip type
        for i in range(self.cmb_chip_type.count()):
            if self.cmb_chip_type.itemData(i) == chip:
                self.cmb_chip_type.setCurrentIndex(i)
                break

        # Auto-fill name if empty.  RomFile exposes ``rom_name`` (the
        # detected ROM title), not ``name`` — fall back to the file stem.
        if not self.txt_export_name.text():
            name = self._rom_name() or "rom_export"
            # Clean up name for filename
            name = name.replace(" ", "_").replace(".", "_")
            self.txt_export_name.setText(name)

        self.btn_export_rom.setEnabled(True)
        self.btn_show_make_cmd.setEnabled(True)

    def _detect_project(self) -> None:
        """Detect OpenROM-GS project in common locations."""
        self._project = find_openrom_gs_project()
        if self._project:
            self.txt_project_path.setText(str(self._project.path))
            self._update_project_status()
            OpenRomExporter.set_openrom_gs_path(self._project.path)
        else:
            self.txt_project_path.setText("")
            self.lbl_project_status.setText("No project detected")
            self._set_status_role("muted")
            self.chk_copy_to_project.setEnabled(False)

    def _browse_project(self) -> None:
        """Browse for OpenROM-GS project directory."""
        path = QFileDialog.getExistingDirectory(
            self,
            "Select OpenROM-GS Project Directory",
            str(Path.home()),
        )
        if path:
            project = OpenRomGsProject.detect(Path(path))
            if project:
                self._project = project
                self.txt_project_path.setText(path)
                self._update_project_status()
                OpenRomExporter.set_openrom_gs_path(Path(path))
                self.project_configured.emit(path)
            else:
                QMessageBox.warning(
                    self,
                    "Invalid Project",
                    "The selected directory does not appear to be an OpenROM-GS project.\n\n"
                    "Expected to find a Makefile with OpenROM-GS or One ROM references."
                )

    def _update_project_status(self) -> None:
        """Update project status display."""
        if not self._project:
            self.lbl_project_status.setText("No project configured")
            self._set_status_role("muted")
            self.chk_copy_to_project.setEnabled(False)
            return

        features = []
        if self._project.has_rust_toolchain:
            features.append("Rust toolchain")
        if self._project.has_32pin_support:
            features.append("32-pin support")

        if features:
            status = f"Ready - {', '.join(features)}"
            self._set_status_role("success")
        else:
            status = "Ready"
            self._set_status_role("info")

        self.lbl_project_status.setText(status)
        self.chk_copy_to_project.setEnabled(True)

    def _export_rom(self) -> None:
        """Export the current ROM image."""
        if not self._rom_file:
            return

        name = self.txt_export_name.text().strip()
        if not name:
            QMessageBox.warning(self, "Missing Name", "Please enter a name for the ROM export.")
            return

        chip_type = self.cmb_chip_type.currentData()
        description = self.txt_description.text().strip()

        self._log(f"Exporting ROM as {name}.bin ({chip_type.value})...")

        result = self._exporter.export_rom(
            data=self._rom_file.data,
            name=name,
            rom_type=self._rom_file.rom_type,
            description=description or f"{self._rom_name()} exported for OpenROM-GS",
            generate_config=self.chk_generate_config.isChecked(),
        )

        if result.success:
            self._log(f"ROM exported to: {result.rom_path}")
            if result.config_path:
                self._log(f"Config saved to: {result.config_path}")

            if self.chk_copy_to_project.isChecked() and self._project:
                if self._exporter.copy_to_openrom_gs(result.rom_path, result.config_path):
                    self._log(f"Copied to OpenROM-GS project: {self._project.path}")
                else:
                    self._log("Warning: Failed to copy to project directory")

            self._log(f"Checksum: {result.checksum}")
            self.export_complete.emit(str(result.rom_path), str(result.config_path or ""))

            QMessageBox.information(
                self,
                "Export Complete",
                f"ROM exported successfully!\n\n"
                f"ROM: {result.rom_path.name}\n"
                f"Size: {result.size:,} bytes\n"
                f"Chip: {result.chip_type.value if result.chip_type else 'N/A'}"
            )
        else:
            self._log(f"Export failed: {result.error}")
            QMessageBox.critical(self, "Export Failed", result.error)

    def _export_packed(self) -> None:
        """Export a packed ROM5 image."""
        if not self._packed_layout:
            QMessageBox.warning(
                self,
                "No Packed Layout",
                "No packed ROM layout available.\n\n"
                "Use ROM5 > Analyze for Packing first."
            )
            return

        name = self.txt_export_name.text().strip()
        if not name:
            name = f"rom5_{self._packed_layout.rom5_variant.lower()}"

        description = self.txt_description.text().strip()

        self._log(f"Exporting packed ROM5 as {name}.bin...")

        result = self._exporter.export_rom5(
            layout=self._packed_layout,
            name=name,
            description=description or f"ROM5 {self._packed_layout.rom5_variant} for OpenROM-GS",
        )

        if result.success:
            self._log(f"Packed ROM exported to: {result.rom_path}")
            self.export_complete.emit(str(result.rom_path), str(result.config_path or ""))

            QMessageBox.information(
                self,
                "Export Complete",
                f"Packed ROM5 exported!\n\n"
                f"Variant: {self._packed_layout.rom5_variant}\n"
                f"Size: {result.size:,} bytes\n"
                f"Free space: {self._packed_layout.free_space:,} bytes"
            )
        else:
            self._log(f"Export failed: {result.error}")
            QMessageBox.critical(self, "Export Failed", result.error)

    def _show_make_command(self) -> None:
        """Show the make command for building OpenROM-GS firmware."""
        name = self.txt_export_name.text().strip() or "rom_export"
        config_path = self._exporter.output_dir / f"{name}.json"

        cmd = self._exporter.get_make_command(
            config_path=config_path,
            hw_rev="iigs-32-a",
            mcu="rp2350b",
        )

        self._log("Make command:")
        self._log(cmd)

        QMessageBox.information(
            self,
            "OpenROM-GS Build Command",
            f"Run this command to build OpenROM-GS firmware:\n\n{cmd}\n\n"
            f"Note: Requires OpenROM-GS project with Rust toolchain installed."
        )

    def _open_output_folder(self) -> None:
        """Open the output folder in file manager."""
        import subprocess
        import sys

        path = self._exporter.output_dir
        path.mkdir(parents=True, exist_ok=True)

        if sys.platform == "win32":
            subprocess.run(["explorer", str(path)])
        elif sys.platform == "darwin":
            subprocess.run(["open", str(path)])
        else:
            subprocess.run(["xdg-open", str(path)])

    def _log(self, message: str) -> None:
        """Add message to output log."""
        self.txt_output.append(message)
        # Scroll to bottom
        scrollbar = self.txt_output.verticalScrollBar()
        scrollbar.setValue(scrollbar.maximum())
