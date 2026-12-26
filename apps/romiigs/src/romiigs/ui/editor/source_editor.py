"""Source Editor widget for editing assembly and source files.

Provides a code editor with syntax highlighting for 65816 assembly,
file tree navigation, and integration with disassembly view.
"""

import logging
from pathlib import Path
from typing import Optional, Dict, Set

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QSplitter, QPlainTextEdit,
    QTreeWidget, QTreeWidgetItem, QLabel, QToolBar, QFileDialog,
    QMessageBox, QTabWidget, QStatusBar, QLineEdit, QComboBox,
    QPushButton, QMenu, QHeaderView,
)
from PySide6.QtCore import Qt, Signal, Slot, QTimer, QRegularExpression
from PySide6.QtGui import (
    QFont, QColor, QTextCharFormat, QSyntaxHighlighter, QTextDocument,
    QAction, QKeySequence, QPainter, QTextFormat, QTextCursor,
)

from romiigs.ui.themes import ThemeManager, ThemeColors

logger = logging.getLogger(__name__)


class Asm65816Highlighter(QSyntaxHighlighter):
    """Syntax highlighter for 65816 assembly language."""

    def __init__(self, document: QTextDocument):
        super().__init__(document)
        self._rules: list[tuple[QRegularExpression, QTextCharFormat]] = []
        self._setup_rules()

    def _setup_rules(self):
        """Set up syntax highlighting rules."""
        # Opcodes - 65816 instruction set
        opcode_format = QTextCharFormat()
        opcode_format.setForeground(QColor("#569CD6"))  # Blue
        opcode_format.setFontWeight(QFont.Bold)

        opcodes = [
            # Load/Store
            "LDA", "LDX", "LDY", "STA", "STX", "STY", "STZ",
            # Transfer
            "TAX", "TAY", "TXA", "TYA", "TSX", "TXS", "TXY", "TYX",
            "TCD", "TDC", "TCS", "TSC",
            # Stack
            "PHA", "PHP", "PHX", "PHY", "PHB", "PHD", "PHK",
            "PLA", "PLP", "PLX", "PLY", "PLB", "PLD",
            "PEA", "PEI", "PER",
            # Arithmetic
            "ADC", "SBC", "INC", "INX", "INY", "DEC", "DEX", "DEY",
            # Compare
            "CMP", "CPX", "CPY",
            # Logic
            "AND", "ORA", "EOR", "BIT",
            # Shift/Rotate
            "ASL", "LSR", "ROL", "ROR",
            # Branch
            "BCC", "BCS", "BEQ", "BMI", "BNE", "BPL", "BRA", "BRL",
            "BVC", "BVS",
            # Jump/Call
            "JMP", "JML", "JSR", "JSL", "RTS", "RTL", "RTI",
            # Status
            "CLC", "CLD", "CLI", "CLV", "SEC", "SED", "SEI",
            "REP", "SEP", "XCE",
            # Block Move
            "MVN", "MVP",
            # Misc
            "NOP", "WDM", "BRK", "COP", "STP", "WAI", "WDC",
            # 65C02 additions
            "TRB", "TSB",
        ]
        pattern = r"\b(" + "|".join(opcodes) + r")\b"
        self._rules.append((
            QRegularExpression(pattern, QRegularExpression.CaseInsensitiveOption),
            opcode_format
        ))

        # Directives
        directive_format = QTextCharFormat()
        directive_format.setForeground(QColor("#C586C0"))  # Purple

        directives = [
            r"\.ORG", r"\.EQU", r"\.DB", r"\.DW", r"\.DL", r"\.DS",
            r"\.BYTE", r"\.WORD", r"\.LONG", r"\.ASCIIZ", r"\.ASCII",
            r"\.INCLUDE", r"\.INCBIN", r"\.MACRO", r"\.ENDM", r"\.ENDMACRO",
            r"\.IF", r"\.ELSE", r"\.ENDIF", r"\.IFDEF", r"\.IFNDEF",
            r"\.PROC", r"\.ENDPROC", r"\.SEGMENT", r"\.CODE", r"\.DATA",
            r"\.EXPORT", r"\.IMPORT", r"\.GLOBAL",
            # MPW-compatible directives
            "ENTRY", "END", "PROC", "ENDP", "FUNC", "ENDF",
            "MACRO", "MEND", "MEXIT", "DC", "DS", "DCB", "EQU", "SET",
            "INCLUDE", "PRINT", "STRING", "IMPORT", "EXPORT",
            "CASE", "MACHINE", "LONGA", "LONGI",
        ]
        pattern = r"\b(" + "|".join(directives) + r")\b"
        self._rules.append((
            QRegularExpression(pattern, QRegularExpression.CaseInsensitiveOption),
            directive_format
        ))

        # Numbers - hex
        number_format = QTextCharFormat()
        number_format.setForeground(QColor("#B5CEA8"))  # Light green

        # $hex, 0xhex, hex with h suffix
        self._rules.append((
            QRegularExpression(r"\$[0-9A-Fa-f]+|\b0x[0-9A-Fa-f]+\b|\b[0-9A-Fa-f]+[hH]\b"),
            number_format
        ))

        # Numbers - decimal and binary
        self._rules.append((
            QRegularExpression(r"\b[0-9]+\b|%[01]+"),
            number_format
        ))

        # Labels (identifier followed by colon, or starting at column 0)
        label_format = QTextCharFormat()
        label_format.setForeground(QColor("#DCDCAA"))  # Yellow
        label_format.setFontWeight(QFont.Bold)

        self._rules.append((
            QRegularExpression(r"^[A-Za-z_][A-Za-z0-9_]*(?=:|\s)"),
            label_format
        ))

        # Registers
        register_format = QTextCharFormat()
        register_format.setForeground(QColor("#9CDCFE"))  # Light blue

        self._rules.append((
            QRegularExpression(r"\b[AXYSaxysPpBbDd]\b"),
            register_format
        ))

        # Strings
        string_format = QTextCharFormat()
        string_format.setForeground(QColor("#CE9178"))  # Orange

        self._rules.append((
            QRegularExpression(r'"[^"]*"'),
            string_format
        ))
        self._rules.append((
            QRegularExpression(r"'[^']*'"),
            string_format
        ))

        # Comments
        comment_format = QTextCharFormat()
        comment_format.setForeground(QColor("#6A9955"))  # Green
        comment_format.setFontItalic(True)

        self._rules.append((
            QRegularExpression(r";.*$"),
            comment_format
        ))
        # Also handle * as comment start (some assemblers)
        self._rules.append((
            QRegularExpression(r"^\*.*$"),
            comment_format
        ))

    def highlightBlock(self, text: str):
        """Apply syntax highlighting to a block of text."""
        for pattern, fmt in self._rules:
            match_iterator = pattern.globalMatch(text)
            while match_iterator.hasNext():
                match = match_iterator.next()
                self.setFormat(match.capturedStart(), match.capturedLength(), fmt)


class LineNumberArea(QWidget):
    """Widget for displaying line numbers in the editor."""

    def __init__(self, editor: "CodeEditor"):
        super().__init__(editor)
        self._editor = editor

    def sizeHint(self):
        return self._editor.line_number_area_width(), 0

    def paintEvent(self, event):
        self._editor.line_number_area_paint_event(event)


class CodeEditor(QPlainTextEdit):
    """Code editor with line numbers and syntax highlighting."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self._line_number_area = LineNumberArea(self)
        self._highlighter: Optional[QSyntaxHighlighter] = None
        self._file_path: Optional[Path] = None
        self._is_modified = False

        self._setup_ui()
        self._connect_signals()

    def _setup_ui(self):
        """Set up the editor UI."""
        font = QFont("Consolas", 10)
        font.setStyleHint(QFont.Monospace)
        self.setFont(font)

        # Tab width
        metrics = self.fontMetrics()
        self.setTabStopDistance(4 * metrics.horizontalAdvance(' '))

        self._apply_chrome_theme()
        ThemeManager.instance().theme_changed.connect(self._apply_chrome_theme)

        self._update_line_number_area_width(0)

    def _apply_chrome_theme(self) -> None:
        theme = ThemeManager.instance().colors
        self.setStyleSheet(f"""
            QPlainTextEdit {{
                background-color: {theme.background};
                color: {theme.foreground};
                selection-background-color: {theme.selection_background};
                border: none;
            }}
        """)
        # Repaint line number area with new theme.
        if hasattr(self, "_line_number_area") and self._line_number_area is not None:
            self._line_number_area.update()

    def _connect_signals(self):
        """Connect editor signals."""
        self.blockCountChanged.connect(self._update_line_number_area_width)
        self.updateRequest.connect(self._update_line_number_area)
        self.cursorPositionChanged.connect(self._highlight_current_line)
        self.textChanged.connect(self._on_text_changed)

    def line_number_area_width(self) -> int:
        """Calculate the width needed for line numbers."""
        digits = 1
        max_num = max(1, self.blockCount())
        while max_num >= 10:
            max_num //= 10
            digits += 1
        space = 10 + self.fontMetrics().horizontalAdvance('9') * digits
        return space

    def _update_line_number_area_width(self, _):
        """Update the viewport margins for line numbers."""
        self.setViewportMargins(self.line_number_area_width(), 0, 0, 0)

    def _update_line_number_area(self, rect, dy):
        """Update the line number area when scrolling."""
        if dy:
            self._line_number_area.scroll(0, dy)
        else:
            self._line_number_area.update(0, rect.y(),
                                          self._line_number_area.width(),
                                          rect.height())
        if rect.contains(self.viewport().rect()):
            self._update_line_number_area_width(0)

    def resizeEvent(self, event):
        """Handle resize to update line number area."""
        super().resizeEvent(event)
        cr = self.contentsRect()
        self._line_number_area.setGeometry(
            cr.left(), cr.top(),
            self.line_number_area_width(), cr.height()
        )

    def line_number_area_paint_event(self, event):
        """Paint the line numbers."""
        theme = ThemeManager.instance().colors
        painter = QPainter(self._line_number_area)
        painter.fillRect(event.rect(), QColor(theme.secondary_background))

        block = self.firstVisibleBlock()
        block_number = block.blockNumber()
        top = int(self.blockBoundingGeometry(block).translated(
            self.contentOffset()).top())
        bottom = top + int(self.blockBoundingRect(block).height())

        painter.setPen(QColor(theme.muted_foreground))
        font = self.font()
        painter.setFont(font)

        while block.isValid() and top <= event.rect().bottom():
            if block.isVisible() and bottom >= event.rect().top():
                number = str(block_number + 1)
                painter.drawText(
                    0, top,
                    self._line_number_area.width() - 5,
                    self.fontMetrics().height(),
                    Qt.AlignRight, number
                )
            block = block.next()
            top = bottom
            bottom = top + int(self.blockBoundingRect(block).height())
            block_number += 1

    def _highlight_current_line(self):
        """Highlight the current line."""
        extra_selections = []

        if not self.isReadOnly():
            selection = QPlainTextEdit.ExtraSelection()
            line_color = QColor(ThemeManager.instance().colors.hover_background)
            selection.format.setBackground(line_color)
            selection.format.setProperty(QTextFormat.FullWidthSelection, True)
            selection.cursor = self.textCursor()
            selection.cursor.clearSelection()
            extra_selections.append(selection)

        self.setExtraSelections(extra_selections)

    def _on_text_changed(self):
        """Handle text changes."""
        self._is_modified = True

    def set_highlighter(self, highlighter_class):
        """Set the syntax highlighter."""
        if self._highlighter:
            self._highlighter.setDocument(None)
        self._highlighter = highlighter_class(self.document())

    def load_file(self, file_path: Path) -> bool:
        """Load a file into the editor."""
        try:
            # Try common encodings
            for encoding in ['utf-8', 'latin-1', 'cp1252', 'macroman']:
                try:
                    text = file_path.read_text(encoding=encoding)
                    break
                except UnicodeDecodeError:
                    continue
            else:
                # Fall back to binary
                text = file_path.read_bytes().decode('latin-1')

            self.setPlainText(text)
            self._file_path = file_path
            self._is_modified = False

            # Set highlighter based on extension
            ext = file_path.suffix.lower()
            if ext in ['.asm', '.s', '.src', '.aii', '.equ']:
                self.set_highlighter(Asm65816Highlighter)

            return True
        except Exception as e:
            logger.error(f"Failed to load file: {e}")
            return False

    def save_file(self, file_path: Optional[Path] = None) -> bool:
        """Save the editor content to a file."""
        path = file_path or self._file_path
        if not path:
            return False

        try:
            path.write_text(self.toPlainText(), encoding='utf-8')
            self._file_path = path
            self._is_modified = False
            return True
        except Exception as e:
            logger.error(f"Failed to save file: {e}")
            return False

    @property
    def file_path(self) -> Optional[Path]:
        return self._file_path

    @property
    def is_modified(self) -> bool:
        return self._is_modified

    def go_to_line(self, line_number: int):
        """Go to a specific line number."""
        block = self.document().findBlockByLineNumber(line_number - 1)
        if block.isValid():
            cursor = QTextCursor(block)
            self.setTextCursor(cursor)
            self.centerCursor()


class FileTreeWidget(QTreeWidget):
    """File tree for browsing source files."""

    file_selected = Signal(Path)
    file_double_clicked = Signal(Path)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._root_path: Optional[Path] = None
        self._setup_ui()

    def _setup_ui(self):
        """Set up the tree widget."""
        self.setHeaderLabels(["Name"])
        self.header().setVisible(False)
        self.setFont(QFont("Consolas", 9))
        self.setAlternatingRowColors(True)

        self.itemClicked.connect(self._on_item_clicked)
        self.itemDoubleClicked.connect(self._on_item_double_clicked)

        self._apply_theme()
        ThemeManager.instance().theme_changed.connect(self._apply_theme)

    def _apply_theme(self) -> None:
        theme = ThemeManager.instance().colors
        self.setStyleSheet(f"""
            QTreeWidget {{
                background-color: {theme.secondary_background};
                color: {theme.foreground};
                border: none;
            }}
            QTreeWidget::item:selected {{
                background-color: {theme.accent};
            }}
            QTreeWidget::item:hover {{
                background-color: {theme.hover_background};
            }}
        """)

    def set_root_path(self, path: Path):
        """Set the root path for the file tree."""
        self._root_path = path
        self._populate_tree()

    def _populate_tree(self):
        """Populate the tree with files."""
        self.clear()
        if not self._root_path or not self._root_path.exists():
            return

        self._add_directory(self._root_path, self.invisibleRootItem())

    def _add_directory(self, path: Path, parent: QTreeWidgetItem, depth: int = 0):
        """Recursively add directory contents."""
        if depth > 5:  # Limit depth
            return

        # Source file extensions
        source_exts = {'.asm', '.s', '.src', '.aii', '.equ', '.c', '.h',
                       '.p', '.pas', '.r', '.rez', '.macros'}

        try:
            items = sorted(path.iterdir(), key=lambda p: (not p.is_dir(), p.name.lower()))

            for item_path in items:
                if item_path.name.startswith('.'):
                    continue

                if item_path.is_dir():
                    dir_item = QTreeWidgetItem([item_path.name])
                    dir_item.setData(0, Qt.UserRole, item_path)
                    parent.addChild(dir_item)
                    self._add_directory(item_path, dir_item, depth + 1)
                elif item_path.suffix.lower() in source_exts:
                    file_item = QTreeWidgetItem([item_path.name])
                    file_item.setData(0, Qt.UserRole, item_path)
                    parent.addChild(file_item)

        except PermissionError:
            pass

    def _on_item_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle item click."""
        path = item.data(0, Qt.UserRole)
        if path and path.is_file():
            self.file_selected.emit(path)

    def _on_item_double_clicked(self, item: QTreeWidgetItem, column: int):
        """Handle item double-click."""
        path = item.data(0, Qt.UserRole)
        if path and path.is_file():
            self.file_double_clicked.emit(path)


class SourceEditorWidget(QWidget):
    """Main Source Editor widget with file tree and tabbed editors."""

    file_opened = Signal(Path)
    file_saved = Signal(Path)
    address_requested = Signal(int)  # Request to navigate to address in disasm

    def __init__(self, parent=None):
        super().__init__(parent)
        self._open_editors: Dict[Path, CodeEditor] = {}
        self._setup_ui()
        self._setup_actions()

    def _setup_ui(self):
        """Set up the widget UI."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)

        # Toolbar — styled by the application-wide theme stylesheet.
        self._toolbar = QToolBar()
        layout.addWidget(self._toolbar)

        # Main splitter
        self._splitter = QSplitter(Qt.Horizontal)
        layout.addWidget(self._splitter, 1)  # Give splitter stretch priority

        # File tree (left)
        tree_container = QWidget()
        tree_container.setMinimumWidth(180)
        tree_layout = QVBoxLayout(tree_container)
        tree_layout.setContentsMargins(4, 4, 4, 4)
        tree_layout.setSpacing(4)

        # Tree header with folder button
        tree_header = QHBoxLayout()
        tree_header.setContentsMargins(0, 0, 0, 0)
        files_label = QLabel("Files")
        files_label.setStyleSheet("font-weight: bold;")
        tree_header.addWidget(files_label)
        tree_header.addStretch()
        self._open_folder_btn = QPushButton("Open...")
        self._open_folder_btn.setMaximumWidth(60)
        self._open_folder_btn.clicked.connect(self._open_folder)
        tree_header.addWidget(self._open_folder_btn)
        tree_layout.addLayout(tree_header)

        self._file_tree = FileTreeWidget()
        self._file_tree.file_double_clicked.connect(self._open_file)
        tree_layout.addWidget(self._file_tree, 1)  # File tree gets stretch

        self._splitter.addWidget(tree_container)

        # Editor tabs (right) — styled by the app-wide theme stylesheet.
        self._editor_tabs = QTabWidget()
        self._editor_tabs.setTabsClosable(True)
        self._editor_tabs.tabCloseRequested.connect(self._close_tab)
        self._splitter.addWidget(self._editor_tabs)

        # Configure splitter behavior
        self._splitter.setStretchFactor(0, 0)  # File tree doesn't stretch
        self._splitter.setStretchFactor(1, 1)  # Editor stretches
        self._splitter.setCollapsible(0, False)  # Don't allow collapsing file tree
        self._splitter.setCollapsible(1, False)  # Don't allow collapsing editor
        self._splitter.setSizes([220, 600])

        # Status bar — accent color tracks the theme.
        self._status_bar = QStatusBar()
        self._apply_status_bar_theme()
        ThemeManager.instance().theme_changed.connect(self._apply_status_bar_theme)
        layout.addWidget(self._status_bar)

        self._line_col_label = QLabel("Ln 1, Col 1")
        self._status_bar.addPermanentWidget(self._line_col_label)

    def _apply_status_bar_theme(self) -> None:
        theme = ThemeManager.instance().colors
        self._status_bar.setStyleSheet(f"""
            QStatusBar {{
                background-color: {theme.accent};
                color: white;
            }}
        """)

    def _setup_actions(self):
        """Set up toolbar actions - clean, logical, simple."""
        # File operations
        new_action = QAction("New", self)
        new_action.setShortcut(QKeySequence.New)
        new_action.triggered.connect(self._new_file)
        self._toolbar.addAction(new_action)

        open_action = QAction("Open", self)
        open_action.setShortcut(QKeySequence.Open)
        open_action.triggered.connect(self._open_file_dialog)
        self._toolbar.addAction(open_action)

        save_action = QAction("Save", self)
        save_action.setShortcut(QKeySequence.Save)
        save_action.triggered.connect(self._save_current)
        self._toolbar.addAction(save_action)

        self._toolbar.addSeparator()

        # Edit operations
        undo_action = QAction("Undo", self)
        undo_action.setShortcut(QKeySequence.Undo)
        undo_action.triggered.connect(self._undo)
        self._toolbar.addAction(undo_action)

        redo_action = QAction("Redo", self)
        redo_action.setShortcut(QKeySequence.Redo)
        redo_action.triggered.connect(self._redo)
        self._toolbar.addAction(redo_action)

        self._toolbar.addSeparator()

        # Search
        find_action = QAction("Find", self)
        find_action.setShortcut(QKeySequence.Find)
        find_action.triggered.connect(self._show_find)
        self._toolbar.addAction(find_action)

        goto_action = QAction("Go to Line", self)
        goto_action.setShortcut(QKeySequence("Ctrl+G"))
        goto_action.triggered.connect(self._show_goto_line)
        self._toolbar.addAction(goto_action)

        self._toolbar.addSeparator()

        # Code editing
        comment_action = QAction("Comment", self)
        comment_action.setShortcut(QKeySequence("Ctrl+/"))
        comment_action.triggered.connect(self._toggle_comment)
        self._toolbar.addAction(comment_action)

        self._toolbar.addSeparator()

        # View
        self._wrap_action = QAction("Wrap", self)
        self._wrap_action.setCheckable(True)
        self._wrap_action.triggered.connect(self._toggle_word_wrap)
        self._toolbar.addAction(self._wrap_action)

    def _open_folder(self):
        """Open a folder for the file tree."""
        path = QFileDialog.getExistingDirectory(
            self, "Open Source Folder",
            str(Path.home())
        )
        if path:
            self._file_tree.set_root_path(Path(path))

    def _open_file(self, file_path: Path):
        """Open a file in the editor."""
        # Check if already open
        if file_path in self._open_editors:
            editor = self._open_editors[file_path]
            index = self._editor_tabs.indexOf(editor)
            self._editor_tabs.setCurrentIndex(index)
            return

        # Create new editor
        editor = CodeEditor()
        if editor.load_file(file_path):
            self._open_editors[file_path] = editor
            index = self._editor_tabs.addTab(editor, file_path.name)
            self._editor_tabs.setCurrentIndex(index)

            # Connect cursor position updates
            editor.cursorPositionChanged.connect(self._update_cursor_position)

            self.file_opened.emit(file_path)
        else:
            QMessageBox.warning(self, "Error", f"Failed to open {file_path}")

    def _open_file_dialog(self):
        """Show file open dialog."""
        file_path, _ = QFileDialog.getOpenFileName(
            self, "Open Source File",
            str(Path.home()),
            "Source Files (*.asm *.s *.src *.c *.p *.r);;All Files (*.*)"
        )
        if file_path:
            self._open_file(Path(file_path))

    def _new_file(self):
        """Create a new file."""
        editor = CodeEditor()
        editor.set_highlighter(Asm65816Highlighter)
        index = self._editor_tabs.addTab(editor, "Untitled")
        self._editor_tabs.setCurrentIndex(index)
        editor.cursorPositionChanged.connect(self._update_cursor_position)

    def _save_current(self):
        """Save the current file."""
        editor = self._editor_tabs.currentWidget()
        if not isinstance(editor, CodeEditor):
            return

        if editor.file_path:
            if editor.save_file():
                self.file_saved.emit(editor.file_path)
                self._status_bar.showMessage("Saved", 2000)
        else:
            self._save_as(editor)

    def _save_as(self, editor: CodeEditor):
        """Save file with new name."""
        file_path, _ = QFileDialog.getSaveFileName(
            self, "Save Source File",
            str(Path.home()),
            "Assembly Files (*.asm);;All Files (*.*)"
        )
        if file_path:
            path = Path(file_path)
            if editor.save_file(path):
                self._open_editors[path] = editor
                index = self._editor_tabs.indexOf(editor)
                self._editor_tabs.setTabText(index, path.name)
                self.file_saved.emit(path)

    def _close_tab(self, index: int):
        """Close a tab."""
        editor = self._editor_tabs.widget(index)
        if isinstance(editor, CodeEditor):
            if editor.is_modified:
                result = QMessageBox.question(
                    self, "Unsaved Changes",
                    f"Save changes to {editor.file_path.name if editor.file_path else 'Untitled'}?",
                    QMessageBox.Save | QMessageBox.Discard | QMessageBox.Cancel
                )
                if result == QMessageBox.Save:
                    if editor.file_path:
                        editor.save_file()
                    else:
                        self._save_as(editor)
                        return
                elif result == QMessageBox.Cancel:
                    return

            if editor.file_path and editor.file_path in self._open_editors:
                del self._open_editors[editor.file_path]

        self._editor_tabs.removeTab(index)

    def _update_cursor_position(self):
        """Update the cursor position in status bar."""
        editor = self._editor_tabs.currentWidget()
        if isinstance(editor, CodeEditor):
            cursor = editor.textCursor()
            line = cursor.blockNumber() + 1
            col = cursor.columnNumber() + 1
            self._line_col_label.setText(f"Ln {line}, Col {col}")

    def _show_find(self):
        """Show find dialog."""
        # Simple find using input dialog for now
        from PySide6.QtWidgets import QInputDialog
        editor = self._editor_tabs.currentWidget()
        if isinstance(editor, CodeEditor):
            text, ok = QInputDialog.getText(self, "Find", "Search for:")
            if ok and text:
                if not editor.find(text):
                    # Wrap around
                    cursor = editor.textCursor()
                    cursor.movePosition(QTextCursor.Start)
                    editor.setTextCursor(cursor)
                    editor.find(text)

    def _show_goto_line(self):
        """Show go to line dialog."""
        from PySide6.QtWidgets import QInputDialog
        editor = self._editor_tabs.currentWidget()
        if isinstance(editor, CodeEditor):
            line, ok = QInputDialog.getInt(
                self, "Go to Line", "Line number:",
                1, 1, editor.document().blockCount()
            )
            if ok:
                editor.go_to_line(line)

    def _undo(self):
        """Undo last edit."""
        editor = self._editor_tabs.currentWidget()
        if isinstance(editor, CodeEditor):
            editor.undo()

    def _redo(self):
        """Redo last undone edit."""
        editor = self._editor_tabs.currentWidget()
        if isinstance(editor, CodeEditor):
            editor.redo()

    def _toggle_comment(self):
        """Toggle comment on selected lines."""
        editor = self._editor_tabs.currentWidget()
        if not isinstance(editor, CodeEditor):
            return

        cursor = editor.textCursor()
        start = cursor.selectionStart()
        end = cursor.selectionEnd()

        # Get the lines in selection
        cursor.setPosition(start)
        cursor.movePosition(QTextCursor.StartOfBlock)
        cursor.setPosition(end, QTextCursor.KeepAnchor)
        cursor.movePosition(QTextCursor.EndOfBlock, QTextCursor.KeepAnchor)

        text = cursor.selectedText()
        lines = text.split('\u2029')  # Qt uses paragraph separator

        # Check if all lines are commented
        all_commented = all(line.lstrip().startswith(';') for line in lines if line.strip())

        # Toggle comments
        new_lines = []
        for line in lines:
            if all_commented:
                # Remove first semicolon
                idx = line.find(';')
                if idx >= 0:
                    line = line[:idx] + line[idx + 1:]
            else:
                # Add semicolon at start
                line = ';' + line
            new_lines.append(line)

        cursor.insertText('\n'.join(new_lines))

    def _toggle_word_wrap(self, checked: bool):
        """Toggle word wrap on all editors."""
        from PySide6.QtWidgets import QPlainTextEdit
        wrap_mode = QPlainTextEdit.LineWrapMode.WidgetWidth if checked else QPlainTextEdit.LineWrapMode.NoWrap
        for editor in self._open_editors.values():
            editor.setLineWrapMode(wrap_mode)
        # Apply to current tab even if not in dict (new unsaved file)
        current = self._editor_tabs.currentWidget()
        if isinstance(current, CodeEditor):
            current.setLineWrapMode(wrap_mode)

    def set_source_root(self, path: Path):
        """Set the source file root for the file tree."""
        self._file_tree.set_root_path(path)

    def open_file_at_line(self, file_path: Path, line: int):
        """Open a file and go to a specific line."""
        self._open_file(file_path)
        if file_path in self._open_editors:
            self._open_editors[file_path].go_to_line(line)

    def get_current_editor(self) -> Optional[CodeEditor]:
        """Get the current code editor."""
        editor = self._editor_tabs.currentWidget()
        return editor if isinstance(editor, CodeEditor) else None
