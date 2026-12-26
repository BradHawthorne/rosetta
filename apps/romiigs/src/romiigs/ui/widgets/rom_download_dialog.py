"""
ROM Download Dialog - Download Apple IIGS ROM images from online mirrors.
"""

from pathlib import Path
from typing import Optional

from PySide6.QtWidgets import (
    QDialog, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QListWidget, QListWidgetItem, QProgressBar, QGroupBox,
    QMessageBox, QFileDialog,
)
from PySide6.QtCore import Qt, Signal, QThread, QObject
from PySide6.QtGui import QFont

from ...core.rom_downloader import (
    get_rom_downloader, RomVersion, RomInfo, DownloadProgress, AVAILABLE_ROMS
)


class DownloadWorker(QObject):
    """Worker thread for downloading ROMs."""
    progress = Signal(int, str)  # percent, status
    finished = Signal(bool, str)  # success, path or error message

    def __init__(self, version: RomVersion):
        super().__init__()
        self.version = version

    def run(self):
        """Download the ROM."""
        downloader = get_rom_downloader()

        def on_progress(p: DownloadProgress):
            self.progress.emit(int(p.percent), p.status)

        path = downloader.download_rom(self.version, progress_callback=on_progress)
        if path:
            self.finished.emit(True, str(path))
        else:
            self.finished.emit(False, "Download failed")


class RomDownloadDialog(QDialog):
    """Dialog for downloading ROM images."""

    rom_downloaded = Signal(str)  # Emitted with path when ROM is downloaded

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Download ROM Images")
        self.setMinimumSize(500, 400)
        self._download_thread: Optional[QThread] = None
        self._setup_ui()
        self._load_rom_list()

    def _setup_ui(self):
        """Set up the dialog UI."""
        from romiigs.ui.themes import ThemeManager
        muted = ThemeManager.instance().colors.muted_foreground

        layout = QVBoxLayout(self)

        # Header
        header = QLabel("Download Apple IIGS ROM Images")
        header.setFont(QFont("Segoe UI", 11, QFont.Bold))
        layout.addWidget(header)

        info = QLabel(
            "ROMs are downloaded from mirrors.apple2.org.za\n"
            "Select a ROM version to download."
        )
        # Muted via theme role rather than a hardcoded #666 so the dialog
        # matches the active theme when opened.
        info.setStyleSheet(f"color: {muted};")
        layout.addWidget(info)

        # ROM list
        list_group = QGroupBox("Available ROMs")
        list_layout = QVBoxLayout(list_group)

        self.rom_list = QListWidget()
        self.rom_list.setFont(QFont("Consolas", 9))
        self.rom_list.itemSelectionChanged.connect(self._on_selection_changed)
        self.rom_list.itemDoubleClicked.connect(self._on_download)
        list_layout.addWidget(self.rom_list)

        layout.addWidget(list_group)

        # Details (muted via theme role, was a hardcoded #888)
        self.details_label = QLabel("Select a ROM to see details")
        self.details_label.setStyleSheet(f"color: {muted}; font-style: italic;")
        layout.addWidget(self.details_label)

        # Progress bar
        self.progress_bar = QProgressBar()
        self.progress_bar.hide()
        layout.addWidget(self.progress_bar)

        self.status_label = QLabel("")
        self.status_label.hide()
        layout.addWidget(self.status_label)

        # Buttons
        button_layout = QHBoxLayout()

        self.download_button = QPushButton("Download")
        self.download_button.setEnabled(False)
        self.download_button.clicked.connect(self._on_download)
        button_layout.addWidget(self.download_button)

        self.open_button = QPushButton("Open Downloaded")
        self.open_button.setEnabled(False)
        self.open_button.clicked.connect(self._on_open_downloaded)
        button_layout.addWidget(self.open_button)

        button_layout.addStretch()

        self.open_folder_button = QPushButton("Open ROM Folder")
        self.open_folder_button.clicked.connect(self._on_open_folder)
        button_layout.addWidget(self.open_folder_button)

        close_button = QPushButton("Close")
        close_button.clicked.connect(self.close)
        button_layout.addWidget(close_button)

        layout.addLayout(button_layout)

    def _load_rom_list(self):
        """Populate the ROM list."""
        self.rom_list.clear()
        downloader = get_rom_downloader()

        for rom in AVAILABLE_ROMS:
            is_downloaded = downloader.is_downloaded(rom.version)
            status = " [Downloaded]" if is_downloaded else ""

            item = QListWidgetItem(f"{rom.name} ({rom.size_kb}KB){status}")
            item.setData(Qt.UserRole, rom)

            if is_downloaded:
                item.setForeground(Qt.darkGreen)

            self.rom_list.addItem(item)

    def _on_selection_changed(self):
        """Handle ROM selection change."""
        items = self.rom_list.selectedItems()
        if not items:
            self.download_button.setEnabled(False)
            self.open_button.setEnabled(False)
            self.details_label.setText("Select a ROM to see details")
            return

        rom: RomInfo = items[0].data(Qt.UserRole)
        downloader = get_rom_downloader()
        is_downloaded = downloader.is_downloaded(rom.version)

        self.details_label.setText(
            f"<b>{rom.name}</b><br>"
            f"{rom.description}<br>"
            f"Size: {rom.size_kb} KB<br>"
            f"File: {rom.filename}"
        )

        self.download_button.setEnabled(not is_downloaded)
        self.download_button.setText("Download" if not is_downloaded else "Already Downloaded")
        self.open_button.setEnabled(is_downloaded)

    def _on_download(self):
        """Start downloading the selected ROM."""
        items = self.rom_list.selectedItems()
        if not items:
            return

        rom: RomInfo = items[0].data(Qt.UserRole)

        # Disable controls during download
        self.download_button.setEnabled(False)
        self.rom_list.setEnabled(False)
        self.progress_bar.show()
        self.progress_bar.setValue(0)
        self.status_label.show()
        self.status_label.setText("Starting download...")

        # Create and start download thread
        self._download_thread = QThread()
        self._worker = DownloadWorker(rom.version)
        self._worker.moveToThread(self._download_thread)

        self._download_thread.started.connect(self._worker.run)
        self._worker.progress.connect(self._on_download_progress)
        self._worker.finished.connect(self._on_download_finished)
        self._worker.finished.connect(self._download_thread.quit)

        self._download_thread.start()

    def _on_download_progress(self, percent: int, status: str):
        """Handle download progress."""
        self.progress_bar.setValue(percent)
        self.status_label.setText(status)

    def _on_download_finished(self, success: bool, result: str):
        """Handle download completion."""
        self.progress_bar.hide()
        self.status_label.hide()
        self.rom_list.setEnabled(True)

        if success:
            self._load_rom_list()  # Refresh list to show downloaded status
            self._on_selection_changed()  # Update button states

            reply = QMessageBox.question(
                self,
                "Download Complete",
                f"ROM downloaded successfully to:\n{result}\n\nOpen this ROM now?",
                QMessageBox.Yes | QMessageBox.No,
                QMessageBox.Yes
            )
            if reply == QMessageBox.Yes:
                self.rom_downloaded.emit(result)
                self.accept()
        else:
            QMessageBox.warning(
                self,
                "Download Failed",
                f"Failed to download ROM:\n{result}"
            )
            self.download_button.setEnabled(True)

    def _on_open_downloaded(self):
        """Open an already downloaded ROM."""
        items = self.rom_list.selectedItems()
        if not items:
            return

        rom: RomInfo = items[0].data(Qt.UserRole)
        downloader = get_rom_downloader()
        path = downloader.get_rom_path(rom.version)

        if path.exists():
            self.rom_downloaded.emit(str(path))
            self.accept()

    def _on_open_folder(self):
        """Open the ROM folder in file explorer."""
        import os
        import subprocess

        downloader = get_rom_downloader()
        folder = downloader.rom_directory
        folder.mkdir(parents=True, exist_ok=True)

        if os.name == 'nt':  # Windows
            os.startfile(str(folder))
        elif os.name == 'posix':  # Linux/Mac
            subprocess.run(['xdg-open', str(folder)])
