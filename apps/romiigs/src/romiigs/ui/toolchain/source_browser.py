"""Source Browser Panel.

Provides a file browser for source code projects with build integration,
showing file status (modified, needs rebuild) and enabling incremental builds.
"""

import logging
from pathlib import Path
from typing import Optional, Dict

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QTreeWidget, QTreeWidgetItem, QSplitter, QTextEdit,
    QToolBar, QFileDialog, QMessageBox, QMenu, QHeaderView,
    QComboBox, QProgressBar,
)
from PySide6.QtCore import Qt, Signal, Slot
from PySide6.QtGui import QFont, QColor, QIcon, QAction

from ...toolchain import (
    BuildProject, BuildProjectLoader, SourceFile,
    IncrementalBuildState, MpwTarget,
)
from romiigs.ui.themes import ThemeManager, ThemeColors

logger = logging.getLogger(__name__)


class SourceTreeWidget(QTreeWidget):
    """Tree widget showing source files with status."""

    file_selected = Signal(Path)
    file_double_clicked = Signal(Path)

    # File-type colors are semantic (language-specific), not theme-dependent.
    ICON_COLORS = {
        'asm': '#4A90D9',      # Blue for assembly
        'c': '#F39C12',         # Orange for C
        'pascal': '#9B59B6',    # Purple for Pascal
        'resource': '#2ECC71',  # Green for resources
        'other': '#95A5A6',     # Gray for others
    }

    def __init__(self, parent=None):
        super().__init__(parent)
        self.project: Optional[BuildProject] = None
        self._setup_ui()
        # Re-populate on theme change so status colors track the theme.
        ThemeManager.instance().theme_changed.connect(self._populate_tree)

    def _setup_ui(self):
        self.setHeaderLabels(["Name", "Type", "Status", "Modified"])
        header = self.header()
        header.setSectionResizeMode(0, QHeaderView.Stretch)
        header.setSectionResizeMode(1, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(2, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(3, QHeaderView.ResizeToContents)

        self.setAlternatingRowColors(True)
        self.setFont(QFont("Consolas", 9))
        self.setContextMenuPolicy(Qt.CustomContextMenu)
        self.customContextMenuRequested.connect(self._show_context_menu)
        self.itemClicked.connect(self._on_item_clicked)
        self.itemDoubleClicked.connect(self._on_item_double_clicked)

    def set_project(self, project: Optional[BuildProject]):
        """Set the project to display."""
        self.project = project
        self._populate_tree()

    def _populate_tree(self):
        """Populate tree with project files."""
        self.clear()

        if not self.project:
            return

        # Group files by directory
        by_dir: Dict[str, list] = {}
        for rel_path, source in self.project.sources.items():
            parts = Path(rel_path).parts
            if len(parts) > 1:
                dir_name = parts[0]
            else:
                dir_name = ""
            by_dir.setdefault(dir_name, []).append((rel_path, source))

        # Add directory nodes
        for dir_name in sorted(by_dir.keys()):
            if dir_name:
                dir_item = QTreeWidgetItem([dir_name, "", "", ""])
                dir_item.setFont(0, QFont("Consolas", 9, QFont.Bold))
                self.addTopLevelItem(dir_item)
                parent = dir_item
            else:
                parent = self.invisibleRootItem()

            # Add files
            for rel_path, source in sorted(by_dir[dir_name], key=lambda x: x[0]):
                item = self._create_file_item(rel_path, source)
                if dir_name:
                    parent.addChild(item)
                else:
                    self.addTopLevelItem(item)

            if dir_name:
                dir_item.setExpanded(True)

    def _create_file_item(self, rel_path: str, source: SourceFile) -> QTreeWidgetItem:
        """Create a tree item for a source file."""
        name = Path(rel_path).name
        status = "Modified" if source.needs_rebuild else "Up to date"

        from datetime import datetime
        mod_time = datetime.fromtimestamp(source.last_modified)
        mod_str = mod_time.strftime("%Y-%m-%d %H:%M")

        item = QTreeWidgetItem([name, source.file_type.upper(), status, mod_str])
        item.setData(0, Qt.UserRole, source)

        # Color code by type (semantic — not theme-dependent).
        color = QColor(self.ICON_COLORS.get(source.file_type, '#95A5A6'))
        item.setForeground(1, color)

        # Status coloring — uses theme roles so Ctrl+T tracks it.
        theme = ThemeManager.instance().colors
        if source.needs_rebuild:
            item.setForeground(2, QColor(theme.diff_removed))
        else:
            item.setForeground(2, QColor(theme.diff_added))

        return item

    def refresh(self):
        """Refresh the file list."""
        self._populate_tree()

    def _on_item_clicked(self, item: QTreeWidgetItem, column: int):
        source = item.data(0, Qt.UserRole)
        if source:
            self.file_selected.emit(source.path)

    def _on_item_double_clicked(self, item: QTreeWidgetItem, column: int):
        source = item.data(0, Qt.UserRole)
        if source:
            self.file_double_clicked.emit(source.path)

    def _show_context_menu(self, pos):
        item = self.itemAt(pos)
        if not item:
            return

        source = item.data(0, Qt.UserRole)
        if not source:
            return

        menu = QMenu(self)

        open_action = menu.addAction("Open File")
        open_action.triggered.connect(lambda: self.file_double_clicked.emit(source.path))

        # NOTE: a per-file "Build This File" action was removed — single-file
        # incremental build isn't plumbed through to a real backend, so it
        # would have been a no-op.  Build targets via the Targets tree
        # (double-click) emit a real ``build_requested`` instead.

        menu.exec_(self.mapToGlobal(pos))


class TargetTreeWidget(QTreeWidget):
    """Tree widget showing build targets."""

    target_selected = Signal(str)
    build_requested = Signal(str)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.targets: Dict[str, MpwTarget] = {}
        self._setup_ui()

    def _setup_ui(self):
        self.setHeaderLabels(["Target", "Dependencies"])
        header = self.header()
        header.setSectionResizeMode(0, QHeaderView.Stretch)
        header.setSectionResizeMode(1, QHeaderView.Stretch)

        self.setAlternatingRowColors(True)
        self.setFont(QFont("Consolas", 9))
        self.itemDoubleClicked.connect(self._on_item_double_clicked)

    def set_targets(self, targets: Dict[str, MpwTarget]):
        """Set build targets."""
        self.targets = targets
        self._populate_tree()

    def _populate_tree(self):
        """Populate with targets."""
        self.clear()

        for name, target in sorted(self.targets.items()):
            deps = ", ".join(target.dependencies) if target.dependencies else "(none)"
            item = QTreeWidgetItem([name, deps])
            item.setData(0, Qt.UserRole, target)
            self.addTopLevelItem(item)

    def _on_item_double_clicked(self, item: QTreeWidgetItem, column: int):
        target = item.data(0, Qt.UserRole)
        if target:
            self.build_requested.emit(target.name)


class SourceBrowserPanel(QWidget):
    """Main source browser panel widget."""

    file_selected = Signal(Path)
    build_requested = Signal(str)  # Target name

    def __init__(self, parent=None):
        super().__init__(parent)
        self.project: Optional[BuildProject] = None
        self.loader = BuildProjectLoader()
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)

        # Toolbar
        toolbar = QToolBar()
        toolbar.setMovable(False)

        # Open project button
        btn_open = QPushButton("Open Project")
        btn_open.setToolTip("Open OpenROM-GS project directory")
        btn_open.clicked.connect(self._open_project)
        toolbar.addWidget(btn_open)

        toolbar.addSeparator()

        # Refresh button
        btn_refresh = QPushButton("Refresh")
        btn_refresh.setToolTip("Refresh project file listing")
        btn_refresh.clicked.connect(self._refresh)
        toolbar.addWidget(btn_refresh)

        # Build all button — emits a real build_requested for the first
        # target.  (A "Build Modified" button was removed: incremental
        # single-file rebuild has no backend, so it only logged.)
        self.btn_build_all = QPushButton("Build All")
        self.btn_build_all.setToolTip("Build all components in project")
        self.btn_build_all.clicked.connect(self._build_all)
        self.btn_build_all.setEnabled(False)
        toolbar.addWidget(self.btn_build_all)

        toolbar.addSeparator()

        # Progress
        self.progress_bar = QProgressBar()
        self.progress_bar.setMaximumWidth(150)
        self.progress_bar.setVisible(False)
        toolbar.addWidget(self.progress_bar)

        layout.addWidget(toolbar)

        # Splitter for trees
        splitter = QSplitter(Qt.Vertical)

        # Source files tree
        self.source_tree = SourceTreeWidget()
        self.source_tree.file_selected.connect(self.file_selected)
        self.source_tree.file_double_clicked.connect(self._open_file)
        splitter.addWidget(self.source_tree)

        # Targets tree
        self.target_tree = TargetTreeWidget()
        self.target_tree.build_requested.connect(self.build_requested)
        splitter.addWidget(self.target_tree)

        splitter.setSizes([300, 100])
        layout.addWidget(splitter)

        # Status bar
        self.status_label = QLabel("No project loaded")
        layout.addWidget(self.status_label)

    @Slot()
    def _open_project(self):
        """Open a project directory."""
        dir_path = QFileDialog.getExistingDirectory(
            self, "Open Project Directory"
        )
        if not dir_path:
            return

        self.load_project(Path(dir_path))

    def load_project(self, path: Path):
        """Load a project from a directory."""
        try:
            self.project = self.loader.load_project(path)
            self.source_tree.set_project(self.project)
            self.target_tree.set_targets(self.project.targets)

            self.btn_build_all.setEnabled(True)

            # Update status
            modified = len(self.project.get_files_to_rebuild())
            self.status_label.setText(
                f"Project: {self.project.name} | "
                f"{len(self.project.sources)} source files | "
                f"{modified} need rebuild"
            )

        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to load project: {e}")
            logger.error(f"Failed to load project: {e}")

    @Slot()
    def _refresh(self):
        """Refresh the project view."""
        if self.project:
            # Re-scan project
            self.project = self.loader.load_project(self.project.root_dir, self.project.name)
            self.source_tree.set_project(self.project)
            self.target_tree.set_targets(self.project.targets)

            modified = len(self.project.get_files_to_rebuild())
            self.status_label.setText(
                f"Project: {self.project.name} | "
                f"{len(self.project.sources)} source files | "
                f"{modified} need rebuild"
            )

    @Slot()
    def _build_all(self):
        """Build all targets."""
        if self.project and self.project.targets:
            first_target = next(iter(self.project.targets.keys()))
            self.build_requested.emit(first_target)

    @Slot(Path)
    def _open_file(self, path: Path):
        """Open a source file in external editor."""
        import subprocess
        import sys

        if sys.platform == 'win32':
            subprocess.Popen(['notepad', str(path)])
        elif sys.platform == 'darwin':
            subprocess.Popen(['open', str(path)])
        else:
            subprocess.Popen(['xdg-open', str(path)])
