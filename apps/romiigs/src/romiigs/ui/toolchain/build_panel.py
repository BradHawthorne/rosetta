"""Build Output Panel for Rosetta Toolchain.

Provides UI for viewing build output, navigating errors, and
managing build operations.
"""

from pathlib import Path
from typing import Optional

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout,
    QTextEdit, QTreeWidget, QTreeWidgetItem,
    QLabel, QPushButton, QProgressBar,
    QSplitter, QToolBar, QHeaderView,
    QFileDialog, QMessageBox, QComboBox
)
from PySide6.QtCore import Qt, Signal, Slot, QThread
from PySide6.QtGui import QFont, QColor, QTextCursor, QAction

from ...toolchain import (
    BuildRunner, BuildResult, BuildMessage, BuildStatus,
    RosettaConfig, BuildTarget
)


class BuildWorker(QThread):
    """Background thread for running builds."""

    finished = Signal(object)  # BuildResult
    progress = Signal(str)     # Status message

    def __init__(self, runner: BuildRunner, target: BuildTarget,
                 config: Optional[RosettaConfig] = None):
        super().__init__()
        self.runner = runner
        self.target = target
        self.config = config

    def run(self):
        self.progress.emit(f"Assembling {self.target.source}...")

        # Get effective settings from config
        includes = []
        defines = {}
        if self.config:
            includes = self.config.get_effective_includes(self.target)
            defines = self.config.get_effective_defines(self.target)
        else:
            includes = self.target.include_dirs
            defines = self.target.defines

        # Resolve paths
        source = self.target.source
        output = self.target.output

        if self.config and self.config.project_dir:
            source = self.config.resolve_path(source)
            output = self.config.resolve_path(output)

        # Run build
        result = self.runner.assemble_and_link(
            source_file=source,
            output_file=output,
            org_address=self.target.org_address,
            include_dirs=includes,
        )

        self.finished.emit(result)


class BuildMessagesWidget(QTreeWidget):
    """Tree widget showing build errors and warnings."""

    message_selected = Signal(str, int, int)  # file, line, column

    def __init__(self, parent=None):
        super().__init__(parent)
        self._setup_ui()

    def _setup_ui(self):
        self.setHeaderLabels(["Type", "Location", "Message"])
        header = self.horizontalHeader() if hasattr(self, 'horizontalHeader') else self.header()
        header.setSectionResizeMode(0, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(1, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(2, QHeaderView.Stretch)
        self.setAlternatingRowColors(True)
        self.setFont(QFont("Consolas", 9))
        self.itemDoubleClicked.connect(self._on_item_clicked)

    def set_messages(self, messages: list[BuildMessage]):
        """Populate tree with build messages."""
        from romiigs.ui.themes import ThemeManager
        self.clear()

        theme = ThemeManager.instance().colors
        level_colors = {
            'error': QColor(theme.error),
            'warning': QColor(theme.warning),
            'note': QColor(theme.info),
            'info': QColor(theme.success),
        }

        for msg in messages:
            item = QTreeWidgetItem([
                msg.level.upper(),
                msg.location,
                msg.message
            ])

            # Color code by level
            color = level_colors.get(msg.level, QColor(theme.muted_foreground))
            item.setForeground(0, color)
            item.setFont(0, QFont("Consolas", 9, QFont.Bold))

            # Store message data for navigation
            item.setData(0, Qt.UserRole, msg)

            self.addTopLevelItem(item)

    def _on_item_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle double-click to navigate to error location."""
        msg = item.data(0, Qt.UserRole)
        if msg and msg.file and msg.line is not None:
            self.message_selected.emit(msg.file, msg.line, msg.column or 0)


class BuildLogWidget(QTextEdit):
    """Text widget showing raw build output."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setReadOnly(True)
        self.setFont(QFont("Consolas", 9))
        self.setLineWrapMode(QTextEdit.NoWrap)

    def append_text(self, text: str, color: Optional[QColor] = None):
        """Append text with optional color."""
        cursor = self.textCursor()
        cursor.movePosition(QTextCursor.End)

        if color:
            format = cursor.charFormat()
            format.setForeground(color)
            cursor.setCharFormat(format)

        cursor.insertText(text)
        self.setTextCursor(cursor)
        self.ensureCursorVisible()

    def append_result(self, result: BuildResult):
        """Append a build result to the log."""
        from romiigs.ui.themes import ThemeManager
        theme = ThemeManager.instance().colors

        # Command
        self.append_text(f"$ {result.command}\n", QColor(theme.muted_foreground))

        # Output
        if result.stdout:
            self.append_text(result.stdout + "\n")
        if result.stderr:
            color = QColor(theme.error) if result.status == BuildStatus.ERROR else None
            self.append_text(result.stderr + "\n", color)

        # Summary
        if result.status == BuildStatus.SUCCESS:
            self.append_text("Build succeeded.\n\n", QColor(theme.success))
        elif result.status == BuildStatus.WARNING:
            self.append_text(
                f"Build succeeded with {result.warning_count} warning(s).\n\n",
                QColor(theme.warning)
            )
        elif result.status == BuildStatus.ERROR:
            self.append_text(
                f"Build failed with {result.error_count} error(s).\n\n",
                QColor(theme.error)
            )
        elif result.status == BuildStatus.NOT_FOUND:
            self.append_text("Build tool not found.\n", QColor(theme.error))
            self.append_text(
                "Romiigs tried to auto-discover asmiigs / linkiigs "
                "relative to the package install but couldn't find them.\n",
                QColor(theme.muted_foreground),
            )
            self.append_text(
                "Fix: either\n"
                "  • run `cmake --build build --config Release` at the repo root\n"
                "    (romiigs will then find build/apps/{asmiigs,linkiigs}/...),\n"
                "  • add asmiigs and linkiigs to your PATH, or\n"
                "  • set explicit paths in rosetta.toml:\n"
                "      [tools]\n"
                "      asmiigs = \"/full/path/to/asmiigs\"\n"
                "      linkiigs = \"/full/path/to/linkiigs\"\n\n",
                QColor(theme.muted_foreground),
            )


class BuildPanel(QWidget):
    """Main build output panel widget."""

    # Signal emitted to navigate to a file location
    navigate_to_file = Signal(str, int, int)  # file, line, column
    # Emitted when the user asks to load a project from the panel itself
    # (the "Open Project…" button).  The shell wires this to the same
    # RosettaConfig.load path used by the Build menu so the tab is
    # self-sufficient without a project pre-loaded.
    open_project_requested = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.runner = BuildRunner()
        self.config: Optional[RosettaConfig] = None
        self.worker: Optional[BuildWorker] = None
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)

        # Toolbar
        toolbar = QToolBar()
        toolbar.setMovable(False)

        # Open Project — makes the panel self-sufficient: it loads a
        # rosetta.toml itself rather than depending on the Build menu.
        self.btn_open_project = QPushButton("Open Project...")
        self.btn_open_project.setToolTip("Load a rosetta.toml project configuration")
        self.btn_open_project.clicked.connect(self.open_project_requested)
        toolbar.addWidget(self.btn_open_project)
        toolbar.addSeparator()

        # Target selector
        self.target_combo = QComboBox()
        self.target_combo.setMinimumWidth(150)
        toolbar.addWidget(QLabel(" Target: "))
        toolbar.addWidget(self.target_combo)
        toolbar.addSeparator()

        # Build button
        self.btn_build = QPushButton("Build")
        self.btn_build.setToolTip("Start build process (Ctrl+B)")
        self.btn_build.clicked.connect(self._on_build)
        toolbar.addWidget(self.btn_build)

        # Stop button
        self.btn_stop = QPushButton("Stop")
        self.btn_stop.setToolTip("Stop running build process")
        self.btn_stop.setEnabled(False)
        self.btn_stop.clicked.connect(self._on_stop)
        toolbar.addWidget(self.btn_stop)

        toolbar.addSeparator()

        # Clear button
        btn_clear = QPushButton("Clear")
        btn_clear.setToolTip("Clear build output")
        btn_clear.clicked.connect(self._on_clear)
        toolbar.addWidget(btn_clear)

        # Progress bar
        toolbar.addWidget(QLabel("  "))
        self.progress_bar = QProgressBar()
        self.progress_bar.setMaximumWidth(200)
        self.progress_bar.setTextVisible(False)
        toolbar.addWidget(self.progress_bar)

        # Status label
        self.status_label = QLabel("Ready")
        toolbar.addWidget(QLabel("  "))
        toolbar.addWidget(self.status_label)

        layout.addWidget(toolbar)

        # Splitter for messages and log
        splitter = QSplitter(Qt.Vertical)

        # Messages tree
        self.messages_widget = BuildMessagesWidget()
        self.messages_widget.message_selected.connect(self._on_message_selected)
        splitter.addWidget(self.messages_widget)

        # Log output
        self.log_widget = BuildLogWidget()
        splitter.addWidget(self.log_widget)

        splitter.setSizes([150, 250])
        layout.addWidget(splitter)

    def set_config(self, config: RosettaConfig):
        """Set the project configuration."""
        self.config = config

        # Update target combo
        self.target_combo.clear()
        for name in config.targets:
            self.target_combo.addItem(name)

        if config.default_target and config.default_target in config.targets:
            self.target_combo.setCurrentText(config.default_target)

        # Update tool paths
        if config.tools.asmiigs:
            self.runner.asmiigs_path = config.tools.asmiigs
        if config.tools.linkiigs:
            self.runner.linkiigs_path = config.tools.linkiigs

    def set_tool_paths(self, asmiigs: Optional[Path] = None,
                       linkiigs: Optional[Path] = None):
        """Set tool paths directly."""
        if asmiigs:
            self.runner.asmiigs_path = asmiigs
        if linkiigs:
            self.runner.linkiigs_path = linkiigs

    @Slot()
    def _on_build(self):
        """Start a build."""
        if not self.config:
            QMessageBox.warning(
                self, "No Project",
                "Please load a project configuration first."
            )
            return

        target_name = self.target_combo.currentText()
        target = self.config.get_target(target_name)

        if not target:
            QMessageBox.warning(
                self, "No Target",
                f"Build target '{target_name}' not found."
            )
            return

        # Start build
        self.btn_build.setEnabled(False)
        self.btn_stop.setEnabled(True)
        self.progress_bar.setRange(0, 0)  # Indeterminate
        self.status_label.setText(f"Building {target_name}...")

        self.worker = BuildWorker(self.runner, target, self.config)
        self.worker.progress.connect(self._on_progress)
        self.worker.finished.connect(self._on_build_finished)
        self.worker.start()

    @Slot()
    def _on_stop(self):
        """Stop the current build."""
        if self.worker and self.worker.isRunning():
            self.worker.terminate()
            self.worker.wait()
            self._reset_ui()
            self.status_label.setText("Build stopped")

    @Slot()
    def _on_clear(self):
        """Clear the output."""
        self.messages_widget.clear()
        self.log_widget.clear()

    @Slot(str)
    def _on_progress(self, message: str):
        """Handle progress update."""
        self.status_label.setText(message)

    @Slot(object)
    def _on_build_finished(self, result: BuildResult):
        """Handle build completion."""
        self._reset_ui()

        # Update messages
        self.messages_widget.set_messages(result.messages)

        # Update log
        self.log_widget.append_result(result)

        # Update status
        if result.status == BuildStatus.SUCCESS:
            self.status_label.setText("Build succeeded")
        elif result.status == BuildStatus.WARNING:
            self.status_label.setText(
                f"Build succeeded ({result.warning_count} warnings)"
            )
        elif result.status == BuildStatus.ERROR:
            self.status_label.setText(
                f"Build failed ({result.error_count} errors)"
            )
        else:
            self.status_label.setText("Build failed")

    def _reset_ui(self):
        """Reset UI after build."""
        self.btn_build.setEnabled(True)
        self.btn_stop.setEnabled(False)
        self.progress_bar.setRange(0, 100)
        self.progress_bar.setValue(0)

    @Slot(str, int, int)
    def _on_message_selected(self, file: str, line: int, column: int):
        """Handle message selection for navigation."""
        self.navigate_to_file.emit(file, line, column)

    def build_target(self, target_name: str):
        """Build a specific target by name."""
        if self.config and target_name in self.config.targets:
            self.target_combo.setCurrentText(target_name)
            self._on_build()
