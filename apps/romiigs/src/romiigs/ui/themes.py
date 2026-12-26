"""
Theme support for ROM Explorer.

Provides light and dark themes with consistent styling
across all UI components.
"""

from enum import Enum
from dataclasses import dataclass
from typing import Callable, List, Optional

from PySide6.QtWidgets import QApplication
from PySide6.QtGui import QPalette, QColor
from PySide6.QtCore import Qt, QObject, Signal


class ThemeMode(Enum):
    """Available theme modes."""
    LIGHT = "light"
    DARK = "dark"
    SYSTEM = "system"  # Follow system preference


@dataclass
class ThemeColors:
    """Color definitions for a theme.

    Roles below are the canonical palette used by the Phase 10.5
    theme-subscription system.  Widgets that style themselves via
    `setStyleSheet` should look up values by role here rather than
    hardcoding hex — otherwise Ctrl+T (toggle light/dark) leaves the
    widget visually stuck on whichever theme was active at
    construction time.
    """
    # Base colors
    background: str
    foreground: str
    secondary_background: str
    border: str

    # Accent colors
    accent: str
    accent_hover: str
    accent_pressed: str

    # Status colors
    success: str
    warning: str
    error: str
    info: str

    # Hex editor colors
    hex_address: str
    hex_bytes: str
    hex_ascii: str
    hex_selection: str
    hex_modified: str

    # Memory map colors
    map_code: str
    map_data: str
    map_empty: str
    map_unknown: str

    # ==== Added in Phase 10.5 for theme-aware widgets ====
    # Widgets that previously carried hardcoded #8b949e, #c9d1d9,
    # #21262d, #30363d, #58a6ff, #3fb950, #d29922, #f85149, etc.
    # now pull from these roles so Ctrl+T restyles them.
    muted_foreground: str      # dim text / hints (was #8b949e, #6e7681)
    card_background: str       # elevated panels within main bg (#1e2128)
    selection_background: str  # list/row highlight (was #264f78-ish)
    hover_background: str      # button/item hover fill
    link: str                  # hyperlink / clickable address
    # Diff / code-path coloring
    diff_added: str            # green success variant for additions
    diff_removed: str          # red error variant for removals
    diff_modified: str         # orange warning variant for edits
    # Graph / chart accents — four distinct hues for dependency/call graphs
    chart_1: str
    chart_2: str
    chart_3: str
    chart_4: str


# Light theme colors
LIGHT_THEME = ThemeColors(
    background="#FFFFFF",
    foreground="#1A1A1A",
    secondary_background="#F5F5F5",
    border="#D0D0D0",

    accent="#0066CC",
    accent_hover="#0077EE",
    accent_pressed="#004499",

    success="#28A745",
    warning="#FFC107",
    error="#DC3545",
    info="#17A2B8",

    hex_address="#666666",
    hex_bytes="#1A1A1A",
    hex_ascii="#0066CC",
    hex_selection="#CCE5FF",
    hex_modified="#FFCCCC",

    map_code="#4CAF50",
    map_data="#2196F3",
    map_empty="#E0E0E0",
    map_unknown="#9E9E9E",

    # Phase 10.5 additions
    muted_foreground="#6E6E6E",
    card_background="#F0F0F0",
    selection_background="#ADD6FF",
    hover_background="#E5E5E5",
    link="#0066CC",
    diff_added="#28A745",
    diff_removed="#DC3545",
    diff_modified="#FFC107",
    chart_1="#0066CC",
    chart_2="#28A745",
    chart_3="#FFC107",
    chart_4="#9C27B0",
)


# Dark theme colors
DARK_THEME = ThemeColors(
    background="#1E1E1E",
    foreground="#D4D4D4",
    secondary_background="#252526",
    border="#3C3C3C",

    accent="#569CD6",
    accent_hover="#6CB0E0",
    accent_pressed="#4080B0",

    success="#4EC9B0",
    warning="#DCDCAA",
    error="#F14C4C",
    info="#9CDCFE",

    hex_address="#858585",
    hex_bytes="#D4D4D4",
    hex_ascii="#9CDCFE",
    hex_selection="#264F78",
    hex_modified="#6B2020",

    map_code="#4EC9B0",
    map_data="#569CD6",
    map_empty="#3C3C3C",
    map_unknown="#6A6A6A",

    # Phase 10.5 additions — carry the GitHub-dark palette that existed
    # hardcoded across 24 widget files before this refactor.
    muted_foreground="#8B949E",
    card_background="#1E2128",
    selection_background="#264F78",
    hover_background="#30363D",
    link="#58A6FF",
    diff_added="#3FB950",
    diff_removed="#F85149",
    diff_modified="#D29922",
    chart_1="#58A6FF",
    chart_2="#3FB950",
    chart_3="#D29922",
    chart_4="#BC8CFF",
)


def get_theme_colors(mode: ThemeMode) -> ThemeColors:
    """Get color definitions for a theme mode."""
    if mode == ThemeMode.DARK:
        return DARK_THEME
    elif mode == ThemeMode.LIGHT:
        return LIGHT_THEME
    else:  # SYSTEM
        # Try to detect system preference
        # This is a simplified check - real implementation would use platform APIs
        return LIGHT_THEME


def generate_stylesheet(colors: ThemeColors) -> str:
    """Generate a complete Qt stylesheet from theme colors."""
    return f"""
/* Main window and containers */
QMainWindow, QWidget {{
    background-color: {colors.background};
    color: {colors.foreground};
}}

/* Menu bar */
QMenuBar {{
    background-color: {colors.secondary_background};
    color: {colors.foreground};
    border-bottom: 1px solid {colors.border};
}}

QMenuBar::item:selected {{
    background-color: {colors.accent};
    color: white;
}}

QMenu {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
}}

QMenu::item:selected {{
    background-color: {colors.accent};
    color: white;
}}

/* Tool bar */
QToolBar {{
    background-color: {colors.secondary_background};
    border-bottom: 1px solid {colors.border};
    spacing: 4px;
    padding: 2px;
}}

QToolButton {{
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 4px;
}}

QToolButton:hover {{
    background-color: {colors.accent_hover};
    border-color: {colors.accent};
}}

QToolButton:pressed {{
    background-color: {colors.accent_pressed};
}}

/* Tab widget */
QTabWidget::pane {{
    border: 1px solid {colors.border};
    background-color: {colors.background};
}}

QTabBar::tab {{
    background-color: {colors.secondary_background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    border-bottom: none;
    padding: 6px 12px;
    margin-right: 2px;
}}

QTabBar::tab:selected {{
    background-color: {colors.background};
    border-bottom: 2px solid {colors.accent};
}}

QTabBar::tab:hover:!selected {{
    background-color: {colors.accent_hover};
    color: white;
}}

/* Tree view */
QTreeView, QTreeWidget {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    alternate-background-color: {colors.secondary_background};
}}

QTreeView::item:selected, QTreeWidget::item:selected {{
    background-color: {colors.accent};
    color: white;
}}

QTreeView::item:hover, QTreeWidget::item:hover {{
    background-color: {colors.hex_selection};
}}

/* List view */
QListView, QListWidget {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
}}

QListView::item:selected, QListWidget::item:selected {{
    background-color: {colors.accent};
    color: white;
}}

/* Table view */
QTableView, QTableWidget {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    gridline-color: {colors.border};
}}

QHeaderView::section {{
    background-color: {colors.secondary_background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    padding: 4px;
}}

/* Scroll bars */
QScrollBar:vertical {{
    background-color: {colors.secondary_background};
    width: 14px;
    margin: 0;
}}

QScrollBar::handle:vertical {{
    background-color: {colors.border};
    min-height: 20px;
    border-radius: 4px;
    margin: 2px;
}}

QScrollBar::handle:vertical:hover {{
    background-color: {colors.accent};
}}

QScrollBar:horizontal {{
    background-color: {colors.secondary_background};
    height: 14px;
    margin: 0;
}}

QScrollBar::handle:horizontal {{
    background-color: {colors.border};
    min-width: 20px;
    border-radius: 4px;
    margin: 2px;
}}

QScrollBar::handle:horizontal:hover {{
    background-color: {colors.accent};
}}

QScrollBar::add-line, QScrollBar::sub-line {{
    height: 0;
    width: 0;
}}

/* Text edit and plain text */
QTextEdit, QPlainTextEdit {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    selection-background-color: {colors.hex_selection};
}}

/* Line edit */
QLineEdit {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    border-radius: 4px;
    padding: 4px 8px;
}}

QLineEdit:focus {{
    border-color: {colors.accent};
}}

/* Push button */
QPushButton {{
    background-color: {colors.secondary_background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    border-radius: 4px;
    padding: 6px 16px;
}}

QPushButton:hover {{
    background-color: {colors.accent_hover};
    border-color: {colors.accent};
    color: white;
}}

QPushButton:pressed {{
    background-color: {colors.accent_pressed};
}}

QPushButton:default {{
    background-color: {colors.accent};
    color: white;
    border-color: {colors.accent};
}}

/* Combo box */
QComboBox {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    border-radius: 4px;
    padding: 4px 8px;
}}

QComboBox:hover {{
    border-color: {colors.accent};
}}

QComboBox::drop-down {{
    border: none;
    width: 20px;
}}

QComboBox QAbstractItemView {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    selection-background-color: {colors.accent};
}}

/* Spin box */
QSpinBox, QDoubleSpinBox {{
    background-color: {colors.background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    border-radius: 4px;
    padding: 4px;
}}

/* Group box */
QGroupBox {{
    color: {colors.foreground};
    border: 1px solid {colors.border};
    border-radius: 4px;
    margin-top: 8px;
    padding-top: 8px;
}}

QGroupBox::title {{
    subcontrol-origin: margin;
    left: 8px;
    padding: 0 4px;
}}

/* Splitter */
QSplitter::handle {{
    background-color: {colors.border};
}}

QSplitter::handle:hover {{
    background-color: {colors.accent};
}}

/* Status bar */
QStatusBar {{
    background-color: {colors.secondary_background};
    color: {colors.foreground};
    border-top: 1px solid {colors.border};
}}

/* Progress bar */
QProgressBar {{
    background-color: {colors.secondary_background};
    border: 1px solid {colors.border};
    border-radius: 4px;
    text-align: center;
}}

QProgressBar::chunk {{
    background-color: {colors.accent};
    border-radius: 3px;
}}

/* Tool tip */
QToolTip {{
    background-color: {colors.secondary_background};
    color: {colors.foreground};
    border: 1px solid {colors.border};
    padding: 4px;
}}

/* Dock widget */
QDockWidget {{
    color: {colors.foreground};
    titlebar-close-icon: none;
    titlebar-normal-icon: none;
}}

QDockWidget::title {{
    background-color: {colors.secondary_background};
    border: 1px solid {colors.border};
    padding: 4px;
}}
"""


class ThemeManager(QObject):
    """Singleton manager for application themes.

    Phase 10.5: emits `theme_changed(ThemeColors)` so widgets that
    style themselves via setStyleSheet (rather than relying solely on
    the app-wide stylesheet) can rebuild their CSS when Ctrl+T flips
    Light ↔ Dark.

    Widgets should NOT hardcode hex colors.  Instead, inherit from
    :class:`ThemeAwareMixin` (or manually connect to
    ``ThemeManager.instance().theme_changed`` with a slot that rebuilds
    the stylesheet from the new :class:`ThemeColors`).
    """

    # Fires with the new ThemeColors whenever the mode changes.
    theme_changed = Signal(object)

    _instance: Optional['ThemeManager'] = None
    _current_mode: ThemeMode = ThemeMode.DARK

    def __init__(self) -> None:
        # QObject requires a parent-or-None; we pass None so the manager
        # outlives individual windows (it's a process-wide singleton).
        super().__init__(None)

    @classmethod
    def instance(cls) -> 'ThemeManager':
        """Get the singleton instance."""
        if cls._instance is None:
            cls._instance = cls()
        return cls._instance

    @property
    def current_mode(self) -> ThemeMode:
        """Get the current theme mode."""
        return self._current_mode

    @property
    def colors(self) -> ThemeColors:
        """Get the current theme colors."""
        return get_theme_colors(self._current_mode)

    def set_theme(self, mode: ThemeMode, app: Optional[QApplication] = None) -> None:
        """
        Set the application theme.

        Args:
            mode: Theme mode to apply
            app: QApplication instance (uses current if None)
        """
        self._current_mode = mode
        colors = get_theme_colors(mode)

        if app is None:
            app = QApplication.instance()

        if app:
            stylesheet = generate_stylesheet(colors)
            app.setStyleSheet(stylesheet)

        # Notify subscribed widgets so they can restyle themselves.
        self.theme_changed.emit(colors)

    def toggle_theme(self, app: Optional[QApplication] = None) -> ThemeMode:
        """
        Toggle between light and dark themes.

        Returns:
            The new theme mode
        """
        if self._current_mode == ThemeMode.LIGHT:
            new_mode = ThemeMode.DARK
        else:
            new_mode = ThemeMode.LIGHT

        self.set_theme(new_mode, app)
        return new_mode


class ThemeAwareMixin:
    """Helper mixin for widgets that want to react to theme changes.

    Usage::

        class MyWidget(ThemeAwareMixin, QWidget):
            def __init__(self, parent=None):
                super().__init__(parent)
                self._subscribe_theme()

            def _apply_theme(self, colors: ThemeColors) -> None:
                self.setStyleSheet(f"background: {colors.card_background};")

    ``_subscribe_theme`` both connects the signal AND calls
    ``_apply_theme`` once with the current colors, so widgets don't need
    to duplicate "initial style + signal handler" logic.
    """

    def _subscribe_theme(self) -> None:
        mgr = ThemeManager.instance()
        mgr.theme_changed.connect(self._apply_theme)
        # Apply current theme immediately so construction-time styling
        # isn't stuck on a default.
        self._apply_theme(mgr.colors)

    def _apply_theme(self, colors: ThemeColors) -> None:  # pragma: no cover
        """Override in subclasses to rebuild stylesheets from theme colors."""
        raise NotImplementedError(
            "ThemeAwareMixin subclasses must implement _apply_theme(colors)"
        )
