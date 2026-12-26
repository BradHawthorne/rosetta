"""Status Bar Chips Widget.

Clickable status chips showing actionable work items:
- Unclassified regions
- AI annotations pending review
- Validation errors
- Documentation gaps

Each chip is clickable to navigate to the relevant panel.
"""

from typing import Optional, Callable

from PySide6.QtWidgets import (
    QWidget, QHBoxLayout, QLabel, QPushButton, QFrame, QSizePolicy
)
from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QFont, QColor

from romiigs.ui.themes import ThemeAwareMixin, ThemeColors


class StatusChip(ThemeAwareMixin, QPushButton):
    """A single clickable status chip.

    `color_role` is the attribute name on :class:`ThemeColors` that
    supplies the chip's accent hue (e.g. ``"link"``, ``"error"``,
    ``"diff_modified"``).  Using semantic roles lets Ctrl+T restyle the
    chip automatically.
    """

    def __init__(self, icon: str, label: str, count: int = 0,
                 color_role: str = "link", parent=None):
        super().__init__(parent)
        self._icon = icon
        self._label = label
        self._count = count
        self._color_role = color_role
        self._current_color: str = "#58A6FF"  # overwritten by _apply_theme
        self.setCursor(Qt.PointingHandCursor)
        self.setFlat(True)
        self._subscribe_theme()

    def _apply_theme(self, colors: ThemeColors) -> None:
        self._current_color = getattr(colors, self._color_role, colors.link)
        self._update_display()

    def _update_display(self):
        if self._count > 0:
            self.setText(f"{self._icon} {self._count} {self._label}")
            c = self._current_color
            self.setStyleSheet(f"""
                QPushButton {{
                    background: {c}22;
                    border: 1px solid {c}44;
                    border-radius: 10px;
                    color: {c};
                    font-size: 11px;
                    font-weight: bold;
                    padding: 2px 8px;
                    margin: 0 2px;
                }}
                QPushButton:hover {{
                    background: {c}44;
                    border-color: {c};
                }}
                QPushButton:pressed {{
                    background: {c}66;
                }}
            """)
            self.setVisible(True)
        else:
            self.setVisible(False)

    def set_count(self, count: int):
        """Update the count displayed on the chip."""
        self._count = count
        self._update_display()

    def set_color_role(self, color_role: str):
        """Change the chip's semantic color role (restyles immediately)."""
        self._color_role = color_role
        # _apply_theme resolves from current ThemeColors
        from romiigs.ui.themes import ThemeManager
        self._apply_theme(ThemeManager.instance().colors)


class StatusChipsWidget(ThemeAwareMixin, QWidget):
    """Container for status bar chips showing actionable items.

    Signals:
        unclassified_clicked: User clicked unclassified regions chip
        ai_pending_clicked: User clicked AI pending review chip
        errors_clicked: User clicked validation errors chip
        undocumented_clicked: User clicked undocumented functions chip
    """

    unclassified_clicked = Signal()
    ai_pending_clicked = Signal()
    errors_clicked = Signal()
    undocumented_clicked = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self._setup_ui()
        self._subscribe_theme()

    def _setup_ui(self):
        layout = QHBoxLayout(self)
        layout.setContentsMargins(4, 0, 4, 0)
        layout.setSpacing(4)

        # Unclassified regions chip (purple accent → chart_4)
        self.unclassified_chip = StatusChip(
            icon="□",
            label="unclassified",
            color_role="chart_4",
        )
        self.unclassified_chip.setToolTip("Click to view unclassified regions")
        self.unclassified_chip.clicked.connect(self.unclassified_clicked.emit)
        layout.addWidget(self.unclassified_chip)

        # AI pending review chip (blue → link)
        self.ai_chip = StatusChip(
            icon="◈",
            label="AI pending",
            color_role="link",
        )
        self.ai_chip.setToolTip("Click to review AI annotations")
        self.ai_chip.clicked.connect(self.ai_pending_clicked.emit)
        layout.addWidget(self.ai_chip)

        # Validation errors chip (red)
        self.errors_chip = StatusChip(
            icon="✗",
            label="errors",
            color_role="error",
        )
        self.errors_chip.setToolTip("Click to view validation errors")
        self.errors_chip.clicked.connect(self.errors_clicked.emit)
        layout.addWidget(self.errors_chip)

        # Undocumented functions chip (gold → warning / diff_modified)
        self.undocumented_chip = StatusChip(
            icon="○",
            label="undocumented",
            color_role="diff_modified",
        )
        self.undocumented_chip.setToolTip("Click to view undocumented functions")
        self.undocumented_chip.clicked.connect(self.undocumented_clicked.emit)
        layout.addWidget(self.undocumented_chip)

        # Spacer
        layout.addStretch()

        # All clear indicator (shown when no issues)
        self.all_clear = QLabel("✓ All clear")
        self.all_clear.setVisible(False)
        layout.addWidget(self.all_clear)

    def _apply_theme(self, colors: ThemeColors) -> None:
        self.all_clear.setStyleSheet(f"""
            QLabel {{
                color: {colors.success};
                font-size: 11px;
                font-weight: bold;
                padding: 2px 8px;
            }}
        """)

    def update_counts(self, unclassified: int = 0, ai_pending: int = 0,
                      errors: int = 0, undocumented: int = 0):
        """Update all chip counts at once."""
        self.unclassified_chip.set_count(unclassified)
        self.ai_chip.set_count(ai_pending)
        self.errors_chip.set_count(errors)
        self.undocumented_chip.set_count(undocumented)

        # Show "all clear" if no issues
        total = unclassified + ai_pending + errors + undocumented
        self.all_clear.setVisible(total == 0)

    def set_unclassified(self, count: int):
        """Update unclassified regions count."""
        self.unclassified_chip.set_count(count)
        self._update_all_clear()

    def set_ai_pending(self, count: int):
        """Update AI pending review count."""
        self.ai_chip.set_count(count)
        self._update_all_clear()

    def set_errors(self, count: int):
        """Update validation errors count."""
        self.errors_chip.set_count(count)
        self._update_all_clear()

    def set_undocumented(self, count: int):
        """Update undocumented functions count."""
        self.undocumented_chip.set_count(count)
        self._update_all_clear()

    def _update_all_clear(self):
        """Update visibility of 'all clear' indicator."""
        total = (
            (self.unclassified_chip._count if self.unclassified_chip._count else 0) +
            (self.ai_chip._count if self.ai_chip._count else 0) +
            (self.errors_chip._count if self.errors_chip._count else 0) +
            (self.undocumented_chip._count if self.undocumented_chip._count else 0)
        )
        self.all_clear.setVisible(total == 0)


class CompactAddressWidget(ThemeAwareMixin, QWidget):
    """Compact address display for status bar.

    Shows: Bank:$Address (Component)
    """

    clicked = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self._setup_ui()
        self._subscribe_theme()

    def _setup_ui(self):
        layout = QHBoxLayout(self)
        layout.setContentsMargins(8, 0, 8, 0)
        layout.setSpacing(4)

        self._separator = QFrame()
        self._separator.setFrameShape(QFrame.VLine)
        layout.addWidget(self._separator)

        self.address_label = QLabel("--:$------")
        layout.addWidget(self.address_label)

        self.component_label = QLabel("")
        layout.addWidget(self.component_label)

    def _apply_theme(self, colors: ThemeColors) -> None:
        self._separator.setStyleSheet(f"color: {colors.border};")
        self.address_label.setStyleSheet(f"""
            QLabel {{
                color: {colors.muted_foreground};
                font-family: 'Consolas', 'Monaco', monospace;
                font-size: 11px;
                padding: 2px 4px;
            }}
        """)
        self.component_label.setStyleSheet(f"""
            QLabel {{
                color: {colors.link};
                font-size: 11px;
                padding: 2px 4px;
            }}
        """)

    def set_address(self, address: int, component: str = ""):
        """Update the displayed address and component."""
        bank = (address >> 16) & 0xFF
        offset = address & 0xFFFF
        self.address_label.setText(f"${bank:02X}:${offset:04X}")

        if component:
            self.component_label.setText(f"({component})")
            self.component_label.setVisible(True)
        else:
            self.component_label.setVisible(False)

    def clear(self):
        """Clear the address display."""
        self.address_label.setText("--:$------")
        self.component_label.setText("")
        self.component_label.setVisible(False)
