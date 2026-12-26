"""Source Correlation View widget for comparing ROM data with source code.

Displays side-by-side view of ROM hex data and corresponding source code,
allowing navigation between addresses and source file locations.
"""

from pathlib import Path
from typing import Optional
from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QSplitter, QTextEdit,
    QComboBox, QLabel, QGroupBox, QPushButton, QFileDialog,
    QProgressDialog, QMessageBox,
)
from PySide6.QtCore import Qt, Signal, QThread, QObject
from PySide6.QtGui import QFont, QColor, QTextCharFormat, QTextCursor

from ...core.rom_definitions import RomDefinitionLoader, ComponentDef
from ...core.source_manager import get_source_manager, DownloadProgress


class SourceDownloadWorker(QObject):
    """Worker thread for downloading source code."""
    progress = Signal(int, str)  # percent, status
    finished = Signal(bool)  # success

    def __init__(self):
        super().__init__()

    def run(self):
        """Download the source code."""
        manager = get_source_manager()

        def on_progress(p: DownloadProgress):
            self.progress.emit(int(p.percent), p.status)

        success = manager.download_source(progress_callback=on_progress)
        self.finished.emit(success)


class SourceCorrelationWidget(QWidget):
    """
    Widget for correlating ROM addresses with source code locations.

    Features:
    - Component selection dropdown
    - Side-by-side ROM hex view and source code view
    - Source file path configuration
    - Synchronized scrolling (optional)
    """

    address_selected = Signal(int)  # Emitted when user clicks an address
    source_file_opened = Signal(str)  # Emitted when source file is loaded

    def __init__(self, parent=None):
        super().__init__(parent)
        self._loader = RomDefinitionLoader()
        self._components: list[ComponentDef] = []
        self._current_component: Optional[ComponentDef] = None
        self._source_base_path: Optional[Path] = None
        self._rom_data: Optional[bytes] = None
        self._download_thread: Optional[QThread] = None
        self._setup_ui()
        self._check_source_available()
        self._load_components()

    def _setup_ui(self):
        """Set up the widget UI."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(5, 5, 5, 5)
        layout.setSpacing(5)

        # Header
        header = QLabel("Source Correlation")
        header.setFont(QFont("Segoe UI", 10, QFont.Bold))
        layout.addWidget(header)

        # Control row
        control_layout = QHBoxLayout()

        # Component selector
        control_layout.addWidget(QLabel("Component:"))
        self.component_combo = QComboBox()
        self.component_combo.setMinimumWidth(200)
        self.component_combo.currentIndexChanged.connect(self._on_component_changed)
        control_layout.addWidget(self.component_combo)

        control_layout.addStretch()

        # Source path button
        self.path_button = QPushButton("Set Source Path...")
        self.path_button.clicked.connect(self._browse_source_path)
        control_layout.addWidget(self.path_button)

        # Download button (shown when source not available)
        self.download_button = QPushButton("Download Source...")
        self.download_button.setToolTip("Download GS/OS 6.0.1 source from Internet Archive")
        self.download_button.clicked.connect(self._download_source)
        self.download_button.hide()  # Initially hidden
        control_layout.addWidget(self.download_button)

        layout.addLayout(control_layout)

        # Info row showing current source file
        self.source_info = QLabel("Source: (select component)")
        self.source_info.setStyleSheet("color: #666;")
        layout.addWidget(self.source_info)

        # Main splitter with hex view and source view
        splitter = QSplitter(Qt.Horizontal)

        # ROM hex view (left side)
        hex_group = QGroupBox("ROM Data")
        hex_layout = QVBoxLayout(hex_group)
        self.hex_view = QTextEdit()
        self.hex_view.setReadOnly(True)
        self.hex_view.setFont(QFont("Consolas", 9))
        self.hex_view.setLineWrapMode(QTextEdit.NoWrap)
        hex_layout.addWidget(self.hex_view)
        splitter.addWidget(hex_group)

        # Source code view (right side)
        source_group = QGroupBox("Source Code")
        source_layout = QVBoxLayout(source_group)
        self.source_view = QTextEdit()
        self.source_view.setReadOnly(True)
        self.source_view.setFont(QFont("Consolas", 9))
        self.source_view.setLineWrapMode(QTextEdit.NoWrap)
        source_layout.addWidget(self.source_view)
        splitter.addWidget(source_group)

        # Equal split
        splitter.setSizes([400, 400])

        layout.addWidget(splitter, stretch=1)

        # Status bar
        self.status_label = QLabel("Ready")
        self.status_label.setStyleSheet("color: #888; font-size: 9px;")
        layout.addWidget(self.status_label)

    def _check_source_available(self):
        """Check if source code is available and update UI accordingly."""
        manager = get_source_manager()
        if manager.is_available:
            self._source_base_path = manager.source_path
            self.path_button.setText(f"Source: .../{manager.source_path.name}")
            self.path_button.setToolTip(str(manager.source_path))
            self.download_button.hide()
            self.status_label.setText(f"Source available: {manager.source_path}")
        else:
            self.download_button.show()
            self.status_label.setText("Source not found - click 'Download Source...' to get it")

    def _download_source(self):
        """Download source code from Internet Archive."""
        reply = QMessageBox.question(
            self,
            "Download GS/OS Source",
            "Download Apple IIGS GS/OS 6.0.1 source code from Internet Archive?\n\n"
            "This will download approximately 42MB and extract to:\n"
            f"{get_source_manager().default_install_path}\n\n"
            "Continue?",
            QMessageBox.Yes | QMessageBox.No,
            QMessageBox.Yes
        )

        if reply != QMessageBox.Yes:
            return

        # Create progress dialog
        self._progress = QProgressDialog(
            "Downloading GS/OS source code...",
            "Cancel",
            0, 100,
            self
        )
        self._progress.setWindowTitle("Downloading Source")
        self._progress.setWindowModality(Qt.WindowModal)
        self._progress.setAutoClose(True)
        self._progress.setAutoReset(True)
        self._progress.show()

        # Create and start download thread
        self._download_thread = QThread()
        self._worker = SourceDownloadWorker()
        self._worker.moveToThread(self._download_thread)

        self._download_thread.started.connect(self._worker.run)
        self._worker.progress.connect(self._on_download_progress)
        self._worker.finished.connect(self._on_download_finished)
        self._worker.finished.connect(self._download_thread.quit)

        self._download_thread.start()

    def _on_download_progress(self, percent: int, status: str):
        """Handle download progress updates."""
        if hasattr(self, '_progress') and self._progress:
            self._progress.setValue(percent)
            self._progress.setLabelText(status)

    def _on_download_finished(self, success: bool):
        """Handle download completion."""
        if hasattr(self, '_progress') and self._progress:
            self._progress.close()

        if success:
            self._check_source_available()
            self._update_views()
            QMessageBox.information(
                self,
                "Download Complete",
                f"GS/OS source code has been downloaded to:\n{get_source_manager().source_path}"
            )
        else:
            QMessageBox.warning(
                self,
                "Download Failed",
                "Failed to download source code.\n\n"
                "Check your internet connection and try again."
            )

    def _load_components(self):
        """Load components from ROM definitions."""
        self.component_combo.clear()
        self.component_combo.addItem("(Select component)", None)

        try:
            # Load all banks for ROM04
            banks = self._loader.load_banks_for_rom("ROM04")
            self._components = []

            for bank in banks:
                for comp in bank.components:
                    # Only include components with source files
                    if comp.source_files:
                        self._components.append(comp)

            # Sort by tool number then name
            self._components.sort(key=lambda c: (c.tool_number or 0xFF, c.name))

            for comp in self._components:
                tool_str = f"${comp.tool_number:02X}" if comp.tool_number else ""
                label = f"{comp.name} ({tool_str})" if tool_str else comp.name
                self.component_combo.addItem(label, comp)

        except Exception as e:
            self.status_label.setText(f"Error loading components: {e}")

    def _on_component_changed(self, index: int):
        """Handle component selection change."""
        if index <= 0:
            self._current_component = None
            self.hex_view.clear()
            self.source_view.clear()
            self.source_info.setText("Source: (select component)")
            return

        comp = self.component_combo.itemData(index)
        if comp:
            self._current_component = comp
            self._update_views()

    def _update_views(self):
        """Update both hex and source views for the current component."""
        if not self._current_component:
            return

        comp = self._current_component

        # Update hex view with placeholder (would need ROM data)
        self._update_hex_view(comp)

        # Update source view
        self._update_source_view(comp)

    def refresh_rom_bytes(self) -> None:
        """Re-render the hex preview from the currently-held _rom_data.

        Wired from main_window._on_bytes_modified so the correlation
        panel's hex preview stays in sync with the primary hex view's
        edits.  Before this hook the panel captured _rom_data once at
        set_rom_data time and never refreshed, silently drifting from
        the live bytes after any user edit or bank switch.
        """
        if self._current_component is not None:
            self._update_hex_view(self._current_component)

    def _update_hex_view(self, comp: ComponentDef):
        """Update the hex view for the given component."""
        lines = []
        lines.append(f"; Component: {comp.name}")
        lines.append(f"; Address:   ${comp.address:06X}")
        lines.append(f"; Size:      ${comp.size:04X} ({comp.size} bytes)")
        if comp.tool_number:
            lines.append(f"; Tool:      ${comp.tool_number:02X}")
        lines.append("")

        if self._rom_data:
            # Show actual ROM data if available
            start = comp.address & 0xFFFF  # Bank-relative offset
            end = min(start + comp.size, start + 256)  # Limit display

            for addr in range(start, end, 16):
                hex_bytes = []
                ascii_str = ""
                for i in range(16):
                    if addr + i < end and addr + i < len(self._rom_data):
                        b = self._rom_data[addr + i]
                        hex_bytes.append(f"{b:02X}")
                        ascii_str += chr(b) if 32 <= b < 127 else "."
                    else:
                        hex_bytes.append("  ")
                        ascii_str += " "

                hex_str = " ".join(hex_bytes[:8]) + "  " + " ".join(hex_bytes[8:])
                lines.append(f"{comp.address + (addr - start):06X}  {hex_str}  {ascii_str}")
        else:
            lines.append("; (No ROM data loaded)")
            lines.append("; Use File > Open ROM to load a ROM image")
            lines.append("")
            lines.append(f"; Expected address range:")
            lines.append(f";   ${comp.address:06X} - ${comp.address + comp.size - 1:06X}")

        self.hex_view.setPlainText("\n".join(lines))

    def _update_source_view(self, comp: ComponentDef):
        """Update the source view for the given component."""
        if not comp.source_files:
            self.source_view.setPlainText("; No source files defined for this component")
            self.source_info.setText("Source: (none)")
            return

        # Try to load the first source file
        source_file = comp.source_files[0]
        self.source_info.setText(f"Source: {source_file}")

        if not self._source_base_path:
            lines = []
            lines.append(f"; Source file: {source_file}")
            lines.append(";")
            lines.append("; GS/OS source code is not available.")
            lines.append(";")
            lines.append("; Options:")
            lines.append(";   1. Click 'Download Source...' to download from Internet Archive")
            lines.append(";   2. Click 'Set Source Path...' if you have the source locally")
            lines.append(";")
            lines.append("; The source will be downloaded to:")
            lines.append(f";   {get_source_manager().default_install_path}")
            self.source_view.setPlainText("\n".join(lines))
            return

        # Try to find and load the source file
        source_path = self._resolve_source_path(source_file)

        if source_path and source_path.exists():
            try:
                content = source_path.read_text(encoding='utf-8', errors='replace')
                self.source_view.setPlainText(content)
                self.source_file_opened.emit(str(source_path))
                self.status_label.setText(f"Loaded: {source_path.name}")
            except Exception as e:
                self.source_view.setPlainText(f"; Error reading source file:\n; {e}")
                self.status_label.setText(f"Error: {e}")
        else:
            lines = []
            lines.append(f"; Source file not found: {source_file}")
            lines.append(";")
            lines.append(f"; Searched in: {self._source_base_path}")
            lines.append(";")
            lines.append("; Available source files for this component:")
            for sf in comp.source_files:
                lines.append(f";   {sf}")
            self.source_view.setPlainText("\n".join(lines))

    def _resolve_source_path(self, source_file: str) -> Optional[Path]:
        """Resolve a source file path relative to the base path."""
        if not self._source_base_path:
            return None

        # Try various path combinations
        candidates = [
            self._source_base_path / source_file,
            self._source_base_path / "GSToolbox" / source_file,
            self._source_base_path / source_file.replace("GSToolbox/", ""),
        ]

        # Handle paths like "GSToolbox/tl/startstop.asm"
        if "/" in source_file:
            parts = source_file.split("/")
            if parts[0] == "GSToolbox" and len(parts) > 1:
                candidates.append(self._source_base_path / "/".join(parts[1:]))

        for candidate in candidates:
            if candidate.exists():
                return candidate

        return None

    def _browse_source_path(self):
        """Open dialog to select source base path."""
        path = QFileDialog.getExistingDirectory(
            self,
            "Select GSToolbox Source Directory",
            str(self._source_base_path) if self._source_base_path else ""
        )
        if path:
            self.set_source_base_path(Path(path))

    def set_source_base_path(self, path: Path):
        """Set the base path for source files."""
        self._source_base_path = path
        self.path_button.setText(f"Source: .../{path.name}")
        self.path_button.setToolTip(str(path))
        self._update_views()
        self.status_label.setText(f"Source path set: {path}")

    def set_rom_data(self, data: bytes, bank: int = 0):
        """Set ROM data for hex display."""
        self._rom_data = data
        self._update_views()

    def select_component(self, component_name: str):
        """Select a component by name."""
        for i in range(self.component_combo.count()):
            comp = self.component_combo.itemData(i)
            if comp and comp.name == component_name:
                self.component_combo.setCurrentIndex(i)
                return True
        return False

    def get_source_files(self) -> list[str]:
        """Get list of all source files from loaded components."""
        files = set()
        for comp in self._components:
            if comp.source_files:
                files.update(comp.source_files)
        return sorted(files)
