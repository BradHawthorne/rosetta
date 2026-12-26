"""Documentation Viewer Widget.

Displays toolbox and component documentation with markdown rendering,
navigation, and address linking.
"""

import re
from pathlib import Path
from typing import Optional, Dict, List

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QSplitter, QTreeWidget,
    QTreeWidgetItem, QTextBrowser, QLineEdit, QLabel, QPushButton,
    QToolBar, QComboBox, QFrame
)
from PySide6.QtCore import Qt, Signal, Slot, QUrl
from PySide6.QtGui import QFont, QAction, QIcon, QTextDocument

from romiigs.ui.themes import ThemeManager, ThemeColors


class DocViewerWidget(QWidget):
    """Documentation viewer with markdown rendering and navigation."""

    # Signals
    address_selected = Signal(int)  # User clicked on an address link
    doc_requested = Signal(str)     # User wants to view a specific doc

    def __init__(self, parent=None):
        super().__init__(parent)
        self._docs_path: Optional[Path] = None
        self._docs_cache: Dict[str, str] = {}
        self._current_doc: Optional[str] = None
        self._history: List[str] = []
        self._history_pos = -1

        self._setup_ui()
        self._load_docs()
        ThemeManager.instance().theme_changed.connect(self._on_theme_changed)

    def _on_theme_changed(self) -> None:
        """Re-apply chrome styling and re-render current doc so markdown
        HTML uses fresh theme colors."""
        self._apply_browser_style()
        self._apply_title_style()
        if self._current_doc:
            # Invalidate cache so markdown is re-rendered with new colors.
            self._docs_cache.pop(self._current_doc, None)
            self._load_document(self._current_doc)

    def _apply_title_style(self) -> None:
        theme = ThemeManager.instance().colors
        self.title_label.setStyleSheet(
            f"color: {theme.link}; padding: 4px;"
        )

    def _setup_ui(self):
        """Set up the UI."""
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)

        # Toolbar
        toolbar = QToolBar()
        toolbar.setMovable(False)
        toolbar.setIconSize(toolbar.iconSize() * 0.8)

        # Navigation buttons
        self.back_btn = QPushButton("◀")
        self.back_btn.setFixedWidth(28)
        self.back_btn.setToolTip("Go back")
        self.back_btn.clicked.connect(self._go_back)
        self.back_btn.setEnabled(False)
        toolbar.addWidget(self.back_btn)

        self.forward_btn = QPushButton("▶")
        self.forward_btn.setFixedWidth(28)
        self.forward_btn.setToolTip("Go forward")
        self.forward_btn.clicked.connect(self._go_forward)
        self.forward_btn.setEnabled(False)
        toolbar.addWidget(self.forward_btn)

        toolbar.addSeparator()

        # Category filter
        toolbar.addWidget(QLabel(" Category: "))
        self.category_combo = QComboBox()
        self.category_combo.addItems([
            "All", "Toolbox", "Firmware", "Reference", "Guides", "Specs"
        ])
        self.category_combo.currentTextChanged.connect(self._on_category_changed)
        toolbar.addWidget(self.category_combo)

        toolbar.addSeparator()

        # Search
        toolbar.addWidget(QLabel(" Search: "))
        self.search_box = QLineEdit()
        self.search_box.setPlaceholderText("Search documentation...")
        self.search_box.setFixedWidth(200)
        self.search_box.textChanged.connect(self._on_search_changed)
        toolbar.addWidget(self.search_box)

        layout.addWidget(toolbar)

        # Main content splitter
        splitter = QSplitter(Qt.Horizontal)
        layout.addWidget(splitter)

        # Left: Document tree
        left_frame = QFrame()
        left_layout = QVBoxLayout(left_frame)
        left_layout.setContentsMargins(4, 4, 4, 4)

        self.doc_tree = QTreeWidget()
        self.doc_tree.setHeaderLabel("Documentation")
        self.doc_tree.itemClicked.connect(self._on_doc_selected)
        self.doc_tree.setMinimumWidth(180)
        left_layout.addWidget(self.doc_tree)

        splitter.addWidget(left_frame)

        # Right: Document viewer
        right_frame = QFrame()
        right_layout = QVBoxLayout(right_frame)
        right_layout.setContentsMargins(4, 4, 4, 4)

        # Title bar
        self.title_label = QLabel("Select a document")
        self.title_label.setFont(QFont("Segoe UI", 12, QFont.Bold))
        right_layout.addWidget(self.title_label)

        # Content browser
        self.content_browser = QTextBrowser()
        self.content_browser.setOpenExternalLinks(False)
        self.content_browser.anchorClicked.connect(self._on_link_clicked)
        self.content_browser.setFont(QFont("Consolas", 10))
        self._apply_browser_style()
        self._apply_title_style()
        right_layout.addWidget(self.content_browser)

        splitter.addWidget(right_frame)

        # Set splitter proportions
        splitter.setSizes([200, 600])

    def _apply_browser_style(self):
        """Apply current theme styling to the browser."""
        theme = ThemeManager.instance().colors
        self.content_browser.setStyleSheet(f"""
            QTextBrowser {{
                background-color: {theme.card_background};
                color: {theme.foreground};
                border: 1px solid {theme.border};
                border-radius: 4px;
                padding: 8px;
            }}
        """)

    def _load_docs(self):
        """Load available documentation files from unified docs directory."""
        self._docs_paths = {}
        self._docs_path = None

        # Primary: repo-root docs/ (unified documentation). Resolved via the
        # shared marker-based resolver so it is independent of this file's depth
        # and the current working directory.
        from romiigs.core.paths import find_docs_base

        here = Path(__file__).parent
        possible_paths = [
            find_docs_base(),       # repo-root docs/ (CWD-independent)
            Path.cwd() / "docs",    # CWD last resort
        ]

        for path in possible_paths:
            if path.exists() and (path / "INDEX.md").exists():
                self._docs_path = path.resolve()
                self._docs_paths["unified"] = self._docs_path
                break

        # Fallback: romiigs internal docs (for standalone use)
        if not self._docs_path:
            romiigs_docs = here.parent.parent.parent / "docs"
            if romiigs_docs.exists():
                self._docs_path = romiigs_docs.resolve()
                self._docs_paths["romiigs"] = romiigs_docs

        # Bank documentation in rom_definitions
        bank_docs = Path(__file__).parent.parent.parent.parent.parent / "resources" / "rom_definitions"
        if bank_docs.exists():
            self._docs_paths["banks"] = bank_docs

        if not self._docs_path and not self._docs_paths:
            return

        self._populate_tree()

    def _populate_tree(self):
        """Populate the document tree from unified docs directory."""
        self.doc_tree.clear()

        if not self._docs_path and not self._docs_paths:
            return

        category = self.category_combo.currentText()
        search_text = self.search_box.text().lower()

        # Toolbox docs
        if category in ["All", "Toolbox"]:
            self._add_toolbox_docs(search_text)

        # Firmware docs
        if category in ["All", "Firmware"]:
            self._add_firmware_docs(search_text)

        # GS/OS docs (new category)
        if category in ["All", "Reference"]:
            self._add_gsos_docs(search_text)

        # Applications docs
        if category in ["All", "Reference"]:
            self._add_applications_docs(search_text)

        # Reference docs (GSInfo, Debugger, etc.)
        if category in ["All", "Reference"]:
            self._add_reference_docs(search_text)

        # Guide docs
        if category in ["All", "Guides"]:
            self._add_guide_docs(search_text)

        # Specification docs
        if category in ["All", "Specs"]:
            self._add_spec_docs(search_text)

        # Analysis docs
        if category in ["All", "Specs"]:
            self._add_analysis_docs(search_text)

    def _add_toolbox_docs(self, search_text: str):
        """Add toolbox documentation to tree."""
        if not self._docs_path:
            return

        toolbox_dir = self._docs_path / "api" / "toolbox"
        if not toolbox_dir.exists():
            toolbox_dir = self._docs_path / "toolbox"
        if not toolbox_dir.exists():
            return

        toolbox_item = QTreeWidgetItem(["📚 Toolbox"])
        toolbox_item.setExpanded(True)

        # Main toolbox docs (ROM analysis)
        for md_file in sorted(toolbox_dir.glob("*.md")):
            if md_file.name == "INDEX.md":
                continue
            name = md_file.stem.replace("_", " ").title()
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            toolbox_item.addChild(item)

        # Source annotations subfolder
        source_dir = self._docs_path / "source" / "annotated" / "GSToolbox"
        if not source_dir.exists():
            source_dir = toolbox_dir / "source"
        if source_dir.exists():
            source_item = QTreeWidgetItem(["Source Annotations"])
            source_item.setExpanded(False)

            for subdir in sorted(source_dir.iterdir()):
                if subdir.is_dir():
                    md_files = list(subdir.rglob("*.md"))
                    if md_files:
                        folder_item = QTreeWidgetItem([subdir.name])
                        folder_item.setExpanded(False)
                        for md_file in sorted(md_files):
                            name = md_file.stem
                            if search_text and search_text not in name.lower() and search_text not in subdir.name.lower():
                                continue
                            item = QTreeWidgetItem([name])
                            item.setData(0, Qt.UserRole, str(md_file))
                            item.setToolTip(0, str(md_file))
                            folder_item.addChild(item)
                        if folder_item.childCount() > 0:
                            source_item.addChild(folder_item)
                elif subdir.suffix == ".md":
                    name = subdir.stem
                    if search_text and search_text not in name.lower():
                        continue
                    item = QTreeWidgetItem([name])
                    item.setData(0, Qt.UserRole, str(subdir))
                    item.setToolTip(0, str(subdir))
                    source_item.addChild(item)

            if source_item.childCount() > 0:
                toolbox_item.addChild(source_item)

        if toolbox_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(toolbox_item)

    def _add_firmware_docs(self, search_text: str):
        """Add firmware documentation to tree."""
        if not self._docs_path:
            return

        # Firmware docs live in the live bank-$FF documentation tree.
        firmware_dir = self._docs_path / "rom" / "bank_ff"
        if not firmware_dir.exists():
            return

        firmware_item = QTreeWidgetItem(["🔧 Firmware"])
        firmware_item.setExpanded(True)

        # Top-level firmware docs
        for md_file in sorted(firmware_dir.glob("*.md")):
            name = md_file.stem.replace("_", " ").replace(".", " ")
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            firmware_item.addChild(item)

        # Firmware component subdirectories
        firmware_components = [
            ("AD3.5Driver", "3.5\" Disk Driver"),
            ("Applesoft", "Applesoft BASIC"),
            ("ATALK", "AppleTalk"),
            ("Diagnostics", "Diagnostics/POST"),
            ("Monitor", "Monitor/Control Panel"),
            ("Serial", "Serial Driver"),
            ("SmartPort", "SmartPort"),
        ]

        for dirname, display_name in firmware_components:
            subdir = firmware_dir / dirname
            if subdir.exists():
                md_files = list(subdir.rglob("*.md"))
                if md_files:
                    folder_item = QTreeWidgetItem([display_name])
                    folder_item.setExpanded(False)
                    for md_file in sorted(md_files):
                        name = md_file.stem
                        if search_text and search_text not in name.lower() and search_text not in display_name.lower():
                            continue
                        item = QTreeWidgetItem([name])
                        item.setData(0, Qt.UserRole, str(md_file))
                        item.setToolTip(0, str(md_file))
                        folder_item.addChild(item)
                    if folder_item.childCount() > 0:
                        firmware_item.addChild(folder_item)

        if firmware_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(firmware_item)

    def _add_gsos_docs(self, search_text: str):
        """Add GS/OS documentation to tree."""
        if not self._docs_path:
            return

        gsos_dir = self._docs_path / "source" / "annotated" / "GS.OS"
        if not gsos_dir.exists():
            gsos_dir = self._docs_path / "api" / "gsos"
        if not gsos_dir.exists():
            return

        gsos_item = QTreeWidgetItem(["💾 GS/OS"])
        gsos_item.setExpanded(True)

        # Top-level GS/OS docs
        for md_file in sorted(gsos_dir.glob("*.md")):
            name = md_file.stem.replace("_", " ").replace(".", " ")
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            gsos_item.addChild(item)

        # GS/OS component subdirectories
        gsos_components = [
            ("Boot", "Boot Sequence"),
            ("OS", "Kernel"),
            ("Loader", "Loader"),
            ("FSTs", "File System Translators"),
            ("Drivers", "Device Drivers"),
            ("DeskAccessories", "Desk Accessories"),
            ("Common", "Common"),
            ("P8", "ProDOS 8"),
        ]

        for dirname, display_name in gsos_components:
            subdir = gsos_dir / dirname
            if subdir.exists():
                folder_item = QTreeWidgetItem([display_name])
                folder_item.setExpanded(False)
                self._add_recursive_docs(subdir, folder_item, search_text)
                if folder_item.childCount() > 0:
                    gsos_item.addChild(folder_item)

        if gsos_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(gsos_item)

    def _add_applications_docs(self, search_text: str):
        """Add applications documentation to tree."""
        if not self._docs_path:
            return

        apps_dir = self._docs_path / "source" / "annotated" / "A.U.G"
        if not apps_dir.exists():
            apps_dir = self._docs_path / "applications"
        if not apps_dir.exists():
            return

        apps_item = QTreeWidgetItem(["🖥️ Applications"])
        apps_item.setExpanded(False)

        # Top-level apps docs
        for md_file in sorted(apps_dir.glob("*.md")):
            name = md_file.stem.replace("_", " ").replace(".", " ")
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            apps_item.addChild(item)

        # Application subdirectories
        app_names = [
            ("Finder", "Finder"),
            ("Installer", "Installer"),
            ("CtlPanel", "Control Panel"),
            ("ADU", "Advanced Disk Utility"),
            ("CloseView", "CloseView"),
            ("EasyAccess", "EasyAccess"),
            ("GSCalcNDA", "Calculator NDA"),
            ("CDRemote", "CD Remote"),
            ("VideoMix", "VideoMix"),
            ("Apple.Bowl", "Apple Bowl"),
        ]

        for dirname, display_name in app_names:
            subdir = apps_dir / dirname
            if subdir.exists():
                md_files = list(subdir.glob("*.md"))
                if md_files:
                    folder_item = QTreeWidgetItem([display_name])
                    folder_item.setExpanded(False)
                    for md_file in sorted(md_files):
                        name = md_file.stem
                        if search_text and search_text not in name.lower() and search_text not in display_name.lower():
                            continue
                        item = QTreeWidgetItem([name])
                        item.setData(0, Qt.UserRole, str(md_file))
                        item.setToolTip(0, str(md_file))
                        folder_item.addChild(item)
                    if folder_item.childCount() > 0:
                        apps_item.addChild(folder_item)

        if apps_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(apps_item)

    def _add_recursive_docs(self, directory: Path, parent_item: QTreeWidgetItem, search_text: str):
        """Recursively add documentation from a directory."""
        # Add files first
        for md_file in sorted(directory.glob("*.md")):
            name = md_file.stem
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            parent_item.addChild(item)

        # Then add subdirectories
        for subdir in sorted(directory.iterdir()):
            if subdir.is_dir():
                md_files = list(subdir.rglob("*.md"))
                if md_files:
                    folder_item = QTreeWidgetItem([subdir.name])
                    folder_item.setExpanded(False)
                    self._add_recursive_docs(subdir, folder_item, search_text)
                    if folder_item.childCount() > 0:
                        parent_item.addChild(folder_item)

    def _add_analysis_docs(self, search_text: str):
        """Add analysis documentation to tree."""
        if not self._docs_path:
            return

        analysis_dir = self._docs_path / "analysis"
        if not analysis_dir.exists():
            return

        analysis_item = QTreeWidgetItem(["🔬 Analysis"])
        analysis_item.setExpanded(False)

        for md_file in sorted(analysis_dir.glob("*.md")):
            name = md_file.stem.replace("_", " ").title()
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            analysis_item.addChild(item)

        if analysis_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(analysis_item)

    def _add_reference_docs(self, search_text: str):
        """Add reference documentation to tree."""
        if not self._docs_path:
            return

        # Reference content lives in BOTH docs/rom and docs/reference (they hold
        # different material), so load from every source dir that exists rather
        # than either/or.
        ref_dirs = [
            d for d in (self._docs_path / "rom", self._docs_path / "reference")
            if d.exists()
        ]
        if not ref_dirs:
            return

        # Main reference docs (GSInfo)
        ref_item = QTreeWidgetItem(["📋 Reference"])
        ref_item.setExpanded(False)

        for ref_dir in ref_dirs:
            # Top-level reference docs (scoped: top-level *.md only)
            for md_file in sorted(ref_dir.glob("*.md")):
                name = md_file.stem.replace("_", " ")
                if search_text and search_text not in name.lower():
                    continue
                item = QTreeWidgetItem([name])
                item.setData(0, Qt.UserRole, str(md_file))
                item.setToolTip(0, str(md_file))
                ref_item.addChild(item)

            # ROM bank subdirectories (bank_fc, bank_fd, bank_fe, bank_ff)
            for bank_dir in sorted(ref_dir.iterdir()):
                if bank_dir.is_dir() and bank_dir.name.startswith("bank_"):
                    bank_item = QTreeWidgetItem([bank_dir.name])
                    bank_item.setExpanded(False)
                    self._add_recursive_docs(bank_dir, bank_item, search_text)
                    if bank_item.childCount() > 0:
                        ref_item.addChild(bank_item)

            # Debugger docs (legacy reference layout)
            debugger_dir = ref_dir / "debugger"
            if debugger_dir.exists():
                dbg_item = QTreeWidgetItem(["Debugger (GSBug)"])
                dbg_item.setExpanded(False)

                for md_file in sorted(debugger_dir.glob("*.md")):
                    name = md_file.stem
                    if search_text and search_text not in name.lower():
                        continue
                    item = QTreeWidgetItem([name])
                    item.setData(0, Qt.UserRole, str(md_file))
                    item.setToolTip(0, str(md_file))
                    dbg_item.addChild(item)

                if dbg_item.childCount() > 0:
                    ref_item.addChild(dbg_item)

            # BASIC.SYSTEM docs
            basic_dir = ref_dir / "basic"
            if basic_dir.exists():
                basic_item = QTreeWidgetItem(["BASIC.SYSTEM"])
                basic_item.setExpanded(False)

                for md_file in sorted(basic_dir.glob("*.md")):
                    name = md_file.stem
                    if search_text and search_text not in name.lower():
                        continue
                    item = QTreeWidgetItem([name])
                    item.setData(0, Qt.UserRole, str(md_file))
                    item.setToolTip(0, str(md_file))
                    basic_item.addChild(item)

                if basic_item.childCount() > 0:
                    ref_item.addChild(basic_item)

            # ROM4 docs
            rom4_dir = ref_dir / "rom4"
            if rom4_dir.exists():
                rom4_item = QTreeWidgetItem(["ROM4 Mark Twain"])
                rom4_item.setExpanded(False)

                for md_file in sorted(rom4_dir.glob("*.md")):
                    name = md_file.stem.replace("_", " ")
                    if search_text and search_text not in name.lower():
                        continue
                    item = QTreeWidgetItem([name])
                    item.setData(0, Qt.UserRole, str(md_file))
                    item.setToolTip(0, str(md_file))
                    rom4_item.addChild(item)

                if rom4_item.childCount() > 0:
                    ref_item.addChild(rom4_item)

        # Bank documentation (from romiigs resources)
        banks_path = self._docs_paths.get("banks")
        if banks_path:
            bank_doc = banks_path / "BANK_DOCUMENTATION.md"
            if bank_doc.exists():
                if not search_text or search_text in "bank":
                    item = QTreeWidgetItem(["Bank Definitions"])
                    item.setData(0, Qt.UserRole, str(bank_doc))
                    ref_item.addChild(item)

        if ref_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(ref_item)

    def _add_guide_docs(self, search_text: str):
        """Add guide documentation to tree."""
        if not self._docs_path:
            return

        guides_dir = self._docs_path / "guides"
        if not guides_dir.exists():
            return

        guides_item = QTreeWidgetItem(["📖 Guides"])
        guides_item.setExpanded(True)

        guide_display_names = {
            "AI_SETUP_GUIDE": "AI/Ollama Setup",
            "PLUGIN_DEVELOPER_GUIDE": "Plugin Development",
            "TROUBLESHOOTING": "Troubleshooting",
            "UI_DESIGN": "UI Design",
        }

        for md_file in sorted(guides_dir.glob("*.md")):
            name = guide_display_names.get(md_file.stem, md_file.stem.replace("_", " ").title())
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            guides_item.addChild(item)

        if guides_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(guides_item)

    def _add_spec_docs(self, search_text: str):
        """Add specification documentation to tree."""
        if not self._docs_path:
            return

        specs_dir = self._docs_path / "specs"
        if not specs_dir.exists():
            return

        specs_item = QTreeWidgetItem(["📐 Specifications"])
        specs_item.setExpanded(True)

        spec_display_names = {
            "ROM5_SPECIFICATION": "ROM5 Format",
            "DATA_STRUCTURES": "Data Structures",
            "REGION_DETECTION": "Region Detection",
            "GSTOOLBOX_ROADMAP": "Toolbox Roadmap",
            "ELEVATOR_PITCH": "Project Overview",
        }

        for md_file in sorted(specs_dir.glob("*.md")):
            name = spec_display_names.get(md_file.stem, md_file.stem.replace("_", " ").title())
            if search_text and search_text not in name.lower():
                continue
            item = QTreeWidgetItem([name])
            item.setData(0, Qt.UserRole, str(md_file))
            item.setToolTip(0, str(md_file))
            specs_item.addChild(item)

        if specs_item.childCount() > 0:
            self.doc_tree.addTopLevelItem(specs_item)

    def _on_category_changed(self, category: str):
        """Handle category filter change."""
        self._populate_tree()

    def _on_search_changed(self, text: str):
        """Handle search text change."""
        self._populate_tree()

    def _on_doc_selected(self, item: QTreeWidgetItem, column: int):
        """Handle document selection."""
        filepath = item.data(0, Qt.UserRole)
        if filepath:
            self._navigate_to(filepath)

    def _navigate_to(self, filepath: str):
        """Navigate to a document."""
        if self._current_doc == filepath:
            return

        # Update history
        if self._current_doc:
            # Truncate forward history
            self._history = self._history[:self._history_pos + 1]
            self._history.append(self._current_doc)
            self._history_pos = len(self._history) - 1

        self._current_doc = filepath
        self._load_document(filepath)
        self._update_nav_buttons()

    def _load_document(self, filepath: str):
        """Load and display a document."""
        path = Path(filepath)
        if not path.exists():
            err = ThemeManager.instance().colors.error
            self.content_browser.setHtml(
                f"<p style='color: {err};'>File not found: {filepath}</p>"
            )
            return

        # Check cache
        if filepath in self._docs_cache:
            content = self._docs_cache[filepath]
        else:
            content = path.read_text(encoding="utf-8")
            self._docs_cache[filepath] = content

        # Update title
        title = path.stem.replace("_", " ").title()
        self.title_label.setText(title)

        # Convert markdown to HTML
        html = self._markdown_to_html(content)
        self.content_browser.setHtml(html)

    def _markdown_to_html(self, markdown: str) -> str:
        """Convert markdown to theme-styled HTML."""
        theme = ThemeManager.instance().colors
        html = markdown

        # Escape HTML entities first (but preserve our tags)
        html = html.replace("&", "&amp;")
        html = html.replace("<", "&lt;")
        html = html.replace(">", "&gt;")

        # Code blocks (``` ... ```)
        def code_block_replace(match):
            lang = match.group(1) or ""
            code = match.group(2)
            return (
                f'<pre style="background: {theme.background}; '
                f'border: 1px solid {theme.border}; border-radius: 6px; '
                f'padding: 12px; overflow-x: auto; font-family: Consolas, monospace; '
                f'font-size: 12px; color: {theme.foreground};">{code}</pre>'
            )

        html = re.sub(r'```(\w*)\n(.*?)```', code_block_replace, html, flags=re.DOTALL)

        # Inline code (`...`)
        html = re.sub(
            r'`([^`]+)`',
            rf'<code style="background: {theme.hover_background}; padding: 2px 6px; '
            rf'border-radius: 3px; font-family: Consolas, monospace; '
            rf'color: {theme.link};">\1</code>',
            html,
        )

        # Headers
        html = re.sub(r'^#### (.+)$', rf'<h4 style="color: {theme.muted_foreground}; font-size: 14px; margin: 16px 0 8px 0; border-bottom: 1px solid {theme.border}; padding-bottom: 4px;">\1</h4>', html, flags=re.MULTILINE)
        html = re.sub(r'^### (.+)$', rf'<h3 style="color: {theme.foreground}; font-size: 16px; margin: 20px 0 10px 0; border-bottom: 1px solid {theme.border}; padding-bottom: 6px;">\1</h3>', html, flags=re.MULTILINE)
        html = re.sub(r'^## (.+)$', rf'<h2 style="color: {theme.foreground}; font-size: 20px; margin: 24px 0 12px 0; border-bottom: 1px solid {theme.border}; padding-bottom: 8px;">\1</h2>', html, flags=re.MULTILINE)
        html = re.sub(r'^# (.+)$', rf'<h1 style="color: {theme.link}; font-size: 28px; margin: 0 0 16px 0; border-bottom: 2px solid {theme.accent}; padding-bottom: 10px;">\1</h1>', html, flags=re.MULTILINE)

        # Bold and italic
        html = re.sub(r'\*\*\*(.+?)\*\*\*', r'<strong><em>\1</em></strong>', html)
        html = re.sub(r'\*\*(.+?)\*\*', rf'<strong style="color: {theme.foreground};">\1</strong>', html)
        html = re.sub(r'\*(.+?)\*', r'<em>\1</em>', html)

        # Links — markdown form
        html = re.sub(r'\[([^\]]+)\]\(([^)]+)\)', rf'<a href="\2" style="color: {theme.link}; text-decoration: none;">\1</a>', html)

        # Detect address patterns like $FE0000 and make them clickable
        def address_replace(match):
            addr_str = match.group(0)
            try:
                addr = int(addr_str[1:], 16)
                return (
                    f'<a href="address:{addr}" style="color: {theme.success}; '
                    f'text-decoration: none; font-family: Consolas, monospace;">{addr_str}</a>'
                )
            except:
                return addr_str

        html = re.sub(r'\$[0-9A-Fa-f]{4,6}', address_replace, html)

        # Tables (simple support)
        lines = html.split('\n')
        in_table = False
        table_html = []
        result_lines = []

        for line in lines:
            if '|' in line and line.strip().startswith('|'):
                if not in_table:
                    in_table = True
                    table_html = ['<table style="border-collapse: collapse; margin: 12px 0; width: 100%;">']

                # Skip separator lines
                if re.match(r'^\|[-:\s|]+\|$', line.strip()):
                    continue

                cells = [c.strip() for c in line.strip().split('|')[1:-1]]
                row_tag = 'th' if not any('<td' in t for t in table_html) else 'td'
                cell_style = f'border: 1px solid {theme.border}; padding: 8px; text-align: left;'
                if row_tag == 'th':
                    cell_style += f' background: {theme.secondary_background}; color: {theme.muted_foreground}; font-weight: bold;'

                row = '<tr>' + ''.join(f'<{row_tag} style="{cell_style}">{c}</{row_tag}>' for c in cells) + '</tr>'
                table_html.append(row)
            else:
                if in_table:
                    table_html.append('</table>')
                    result_lines.append('\n'.join(table_html))
                    in_table = False
                    table_html = []
                result_lines.append(line)

        if in_table:
            table_html.append('</table>')
            result_lines.append('\n'.join(table_html))

        html = '\n'.join(result_lines)

        # Lists
        html = re.sub(r'^- (.+)$', rf'<li style="margin: 4px 0; color: {theme.foreground};">\1</li>', html, flags=re.MULTILINE)
        html = re.sub(r'^(\d+)\. (.+)$', rf'<li style="margin: 4px 0; color: {theme.foreground};">\2</li>', html, flags=re.MULTILINE)

        # Blockquotes
        html = re.sub(r'^&gt; (.+)$', rf'<blockquote style="border-left: 4px solid {theme.accent}; padding-left: 16px; color: {theme.muted_foreground}; margin: 12px 0;">\1</blockquote>', html, flags=re.MULTILINE)

        # Horizontal rules
        html = re.sub(r'^---+$', rf'<hr style="border: 0; border-top: 1px solid {theme.border}; margin: 20px 0;">', html, flags=re.MULTILINE)

        # Paragraphs (wrap remaining text)
        html = re.sub(r'\n\n+', '</p><p style="margin: 12px 0; line-height: 1.6;">', html)

        # Wrap in body
        html = f'''
        <html>
        <body style="background: {theme.card_background}; color: {theme.foreground}; font-family: 'Segoe UI', sans-serif; font-size: 14px; padding: 16px; margin: 0;">
        <p style="margin: 12px 0; line-height: 1.6;">
        {html}
        </p>
        </body>
        </html>
        '''

        return html

    def _on_link_clicked(self, url: QUrl):
        """Handle link clicks."""
        scheme = url.scheme()
        path = url.toString()

        if scheme == "address":
            # Address link - emit signal
            try:
                addr = int(url.path())
                self.address_selected.emit(addr)
            except ValueError:
                pass
        elif scheme in ["http", "https"]:
            # External link - open in browser
            import webbrowser
            webbrowser.open(path)
        elif scheme == "file" or not scheme:
            # Internal doc link
            target = url.path() or url.toString()
            if target.endswith(".md"):
                # Find the document
                if self._docs_path:
                    full_path = self._docs_path / target
                    if full_path.exists():
                        self._navigate_to(str(full_path))

    def _go_back(self):
        """Navigate back in history."""
        if self._history_pos > 0:
            self._history_pos -= 1
            filepath = self._history[self._history_pos]
            self._current_doc = filepath
            self._load_document(filepath)
            self._update_nav_buttons()

    def _go_forward(self):
        """Navigate forward in history."""
        if self._history_pos < len(self._history) - 1:
            self._history_pos += 1
            filepath = self._history[self._history_pos]
            self._current_doc = filepath
            self._load_document(filepath)
            self._update_nav_buttons()

    def _update_nav_buttons(self):
        """Update navigation button states."""
        self.back_btn.setEnabled(self._history_pos > 0)
        self.forward_btn.setEnabled(self._history_pos < len(self._history) - 1)

    def show_doc(self, doc_name: str):
        """Show a specific document by name or relative path."""
        if not self._docs_path or not doc_name:
            return

        doc_name_norm = str(doc_name).strip().replace('\\', '/')

        # Direct path relative to docs root
        candidate = self._docs_path / doc_name_norm
        if candidate.exists():
            self._navigate_to(str(candidate))
            return

        # Add .md if missing
        if not doc_name_norm.lower().endswith('.md'):
            candidate = self._docs_path / f"{doc_name_norm}.md"
            if candidate.exists():
                self._navigate_to(str(candidate))
                return

        # Path suffix match (handles doc_ref like "Serial/Serial.md")
        matches = []
        for md_file in self._docs_path.rglob('*.md'):
            rel = md_file.relative_to(self._docs_path).as_posix()
            if rel.lower().endswith(doc_name_norm.lower()):
                matches.append(md_file)

        if matches:
            preferred_prefixes = ['source/annotated', 'rom']
            for prefix in preferred_prefixes:
                for md_file in matches:
                    rel = md_file.relative_to(self._docs_path).as_posix().lower()
                    if rel.startswith(prefix):
                        self._navigate_to(str(md_file))
                        return

            matches.sort(key=lambda p: len(str(p)))
            self._navigate_to(str(matches[0]))
            return

        # Fallback: match by stem
        for md_file in self._docs_path.rglob('*.md'):
            if doc_name_norm.lower() in md_file.stem.lower():
                self._navigate_to(str(md_file))
                return

    def search_docs(self, query: str) -> List[tuple]:
        """Search across all documents, return list of (filepath, title, snippet)."""
        results = []
        if not self._docs_path:
            return results

        query_lower = query.lower()

        for md_file in self._docs_path.rglob("*.md"):
            try:
                content = md_file.read_text(encoding="utf-8")
                if query_lower in content.lower():
                    # Find a snippet around the match
                    idx = content.lower().find(query_lower)
                    start = max(0, idx - 50)
                    end = min(len(content), idx + len(query) + 50)
                    snippet = content[start:end].replace('\n', ' ')
                    if start > 0:
                        snippet = "..." + snippet
                    if end < len(content):
                        snippet = snippet + "..."

                    title = md_file.stem.replace("_", " ").title()
                    results.append((str(md_file), title, snippet))
            except:
                continue

        return results
