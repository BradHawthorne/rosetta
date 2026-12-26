"""Pipeline Progress Widget.

Provides an actionable overview of ROM reverse engineering progress,
organized by workflow stage. Every element is clickable to navigate
to work that needs attention.

Replaces vanity infographics with actionable progress tracking.
"""

from dataclasses import dataclass, field
from typing import Optional, List, Callable
from enum import Enum

from PySide6.QtWidgets import (
    QWidget, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QFrame, QScrollArea, QSizePolicy, QToolButton
)
from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QFont, QColor, QPainter, QPainterPath, QBrush, QPen

from romiigs.ui.themes import ThemeManager, ThemeColors


class PipelineStage(Enum):
    """Stages in the ROM reverse engineering pipeline."""
    DISCOVER = "Discover"
    CLASSIFY = "Classify"
    DOCUMENT = "Document"
    VALIDATE = "Validate"
    EDIT = "Edit"
    BUILD = "Build"


@dataclass
class StageStatus:
    """Status of a pipeline stage."""
    stage: PipelineStage
    progress: float = 0.0  # 0.0 to 1.0
    total_items: int = 0
    completed_items: int = 0
    blocking_issues: List[str] = field(default_factory=list)
    action_items: List[tuple] = field(default_factory=list)  # (description, callback_key, count)


@dataclass
class ActionItem:
    """An actionable work item."""
    description: str
    address: Optional[int] = None
    count: int = 1
    category: str = ""
    priority: int = 0  # Higher = more important


class ProgressBar(QWidget):
    """Custom progress bar with stage coloring."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self._progress = 0.0
        self._color = QColor(88, 166, 255)
        self.setFixedHeight(8)
        self.setMinimumWidth(100)

    def set_progress(self, value: float, color: QColor = None):
        self._progress = max(0.0, min(1.0, value))
        if color:
            self._color = color
        self.update()

    def paintEvent(self, event):
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)

        # Background — pull from the current theme so the track contrasts
        # appropriately in Light vs Dark.
        bg_color = QColor(ThemeManager.instance().colors.hover_background)
        bg_path = QPainterPath()
        bg_path.addRoundedRect(0, 0, self.width(), self.height(), 4, 4)
        painter.fillPath(bg_path, QBrush(bg_color))

        # Progress
        if self._progress > 0:
            prog_width = self.width() * self._progress
            prog_path = QPainterPath()
            prog_path.addRoundedRect(0, 0, prog_width, self.height(), 4, 4)
            painter.fillPath(prog_path, QBrush(self._color))


class StageWidget(QFrame):
    """Widget displaying a single pipeline stage with progress and actions."""

    action_clicked = Signal(str, object)  # (action_key, data)

    STAGE_COLORS = {
        PipelineStage.DISCOVER: QColor(88, 166, 255),   # Blue
        PipelineStage.CLASSIFY: QColor(163, 113, 247),  # Purple
        PipelineStage.DOCUMENT: QColor(63, 185, 80),    # Green
        PipelineStage.VALIDATE: QColor(210, 153, 34),   # Gold
        PipelineStage.EDIT: QColor(56, 189, 248),       # Cyan
        PipelineStage.BUILD: QColor(255, 123, 114),     # Coral
    }

    STAGE_DESCRIPTIONS = {
        PipelineStage.DISCOVER: (
            "WHY: Raw bytes need entry points to know where code starts vs data. "
            "HOW: Scan CPU vectors, toolbox dispatch tables, and signature patterns."
        ),
        PipelineStage.CLASSIFY: (
            "WHY: Disassembling data as code produces garbage. "
            "HOW: Control flow analysis marks CODE regions; heuristics detect strings, pointers, tables."
        ),
        PipelineStage.DOCUMENT: (
            "WHY: 'LDA $C034' is useless without context. "
            "HOW: Add symbols, comments, and AI-generated annotations explaining intent."
        ),
        PipelineStage.VALIDATE: (
            "WHY: Toolchain must produce identical bytes or patches will break. "
            "HOW: Disassemble → reassemble → compare. 100% match = trusted output."
        ),
        PipelineStage.EDIT: (
            "WHY: Modify ROM to fix bugs, add features, or customize behavior. "
            "HOW: Define byte patches, inject code in free space. Optional stage."
        ),
        PipelineStage.BUILD: (
            "WHY: Produce a working ROM image from modifications. "
            "HOW: Apply patches to baseline, validate constraints, output binary for emulator/EPROM."
        ),
    }

    def __init__(self, stage: PipelineStage, parent=None):
        super().__init__(parent)
        self._stage = stage
        self._status: Optional[StageStatus] = None
        self._expanded = True
        self._setup_ui()
        ThemeManager.instance().theme_changed.connect(self._apply_theme)
        self._apply_theme()

    def _apply_theme(self) -> None:
        theme = ThemeManager.instance().colors
        self.setStyleSheet(f"""
            StageWidget {{
                background: {theme.card_background};
                border-radius: 6px;
                margin: 2px;
            }}
        """)
        self.expand_btn.setStyleSheet(
            f"QToolButton {{ border: none; color: {theme.muted_foreground}; }}"
        )
        color = self.STAGE_COLORS[self._stage]
        self.name_label.setStyleSheet(f"""
            QLabel {{
                color: {color.name()};
                font-weight: bold;
                font-size: 11px;
            }}
        """)
        self.percent_label.setStyleSheet(
            f"color: {theme.muted_foreground}; font-size: 11px; min-width: 40px;"
        )
        self.desc_label.setStyleSheet(
            f"color: {theme.muted_foreground}; font-size: 10px; "
            "margin-left: 20px; margin-right: 8px;"
        )

    def _setup_ui(self):
        self.setFrameStyle(QFrame.NoFrame)

        layout = QVBoxLayout(self)
        layout.setContentsMargins(12, 8, 12, 8)
        layout.setSpacing(6)

        # Header row
        header = QHBoxLayout()

        # Expand/collapse button
        self.expand_btn = QToolButton()
        self.expand_btn.setText("▼")
        self.expand_btn.clicked.connect(self._toggle_expand)
        header.addWidget(self.expand_btn)

        # Stage name
        color = self.STAGE_COLORS[self._stage]
        self.name_label = QLabel(self._stage.value.upper())
        header.addWidget(self.name_label)

        header.addSpacing(10)

        # Progress bar
        self.progress_bar = ProgressBar()
        self.progress_bar.set_progress(0, color)
        header.addWidget(self.progress_bar, 1)

        # Percentage
        self.percent_label = QLabel("0%")
        self.percent_label.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
        header.addWidget(self.percent_label)

        layout.addLayout(header)

        # Description
        self.desc_label = QLabel(self.STAGE_DESCRIPTIONS[self._stage])
        self.desc_label.setWordWrap(True)
        layout.addWidget(self.desc_label)

        # Action items container
        self.actions_widget = QWidget()
        self.actions_layout = QVBoxLayout(self.actions_widget)
        self.actions_layout.setContentsMargins(20, 4, 0, 0)
        self.actions_layout.setSpacing(2)
        layout.addWidget(self.actions_widget)

    def _toggle_expand(self):
        self._expanded = not self._expanded
        self.expand_btn.setText("▼" if self._expanded else "▶")
        self.actions_widget.setVisible(self._expanded)
        self.desc_label.setVisible(self._expanded)

    def set_status(self, status: StageStatus):
        """Update the stage status display."""
        self._status = status
        theme = ThemeManager.instance().colors

        # Update progress
        self.progress_bar.set_progress(status.progress)
        pct = int(status.progress * 100)
        self.percent_label.setText(f"{pct}%")

        # Update color based on status
        color = self.STAGE_COLORS[self._stage]
        if status.progress >= 1.0:
            color = QColor(theme.success)
        elif status.blocking_issues:
            color = QColor(theme.error)

        self.progress_bar.set_progress(status.progress, color)

        # Clear old actions
        while self.actions_layout.count():
            item = self.actions_layout.takeAt(0)
            if item.widget():
                item.widget().deleteLater()

        # Add blocking issues
        for issue in status.blocking_issues[:3]:
            self._add_action_row(issue, "blocking", None, is_error=True)

        # Add action items
        for desc, key, count in status.action_items[:5]:
            self._add_action_row(desc, key, count)

        # Show completion message if done
        if status.progress >= 1.0 and not status.action_items:
            done_label = QLabel("✓ Complete")
            done_label.setStyleSheet(
                f"color: {theme.success}; font-size: 10px;"
            )
            self.actions_layout.addWidget(done_label)

    def _add_action_row(self, description: str, action_key: str,
                        count: Optional[int], is_error: bool = False):
        """Add an actionable row."""
        theme = ThemeManager.instance().colors
        row = QHBoxLayout()

        # Icon
        icon_color = theme.error if is_error else theme.muted_foreground
        icon_text = "✗" if is_error else "→"
        icon = QLabel(icon_text)
        icon.setStyleSheet(f"color: {icon_color}; font-size: 10px;")
        icon.setFixedWidth(12)
        row.addWidget(icon)

        # Description with count
        if count and count > 1:
            text = f"{description} ({count})"
        else:
            text = description

        text_color = theme.error if is_error else theme.foreground
        desc_btn = QPushButton(text)
        desc_btn.setStyleSheet(f"""
            QPushButton {{
                background: transparent;
                border: none;
                color: {text_color};
                font-size: 10px;
                text-align: left;
                padding: 2px;
            }}
            QPushButton:hover {{
                color: {theme.link};
                text-decoration: underline;
            }}
        """)
        desc_btn.setCursor(Qt.PointingHandCursor)
        desc_btn.clicked.connect(lambda: self.action_clicked.emit(action_key, description))
        row.addWidget(desc_btn, 1)

        # Go button
        if not is_error:
            go_btn = QPushButton("▶")
            go_btn.setFixedSize(20, 20)
            go_btn.setStyleSheet(f"""
                QPushButton {{
                    background: {theme.hover_background};
                    border: none;
                    border-radius: 3px;
                    color: {theme.muted_foreground};
                    font-size: 8px;
                }}
                QPushButton:hover {{
                    background: {theme.accent};
                    color: white;
                }}
            """)
            go_btn.setCursor(Qt.PointingHandCursor)
            go_btn.clicked.connect(lambda: self.action_clicked.emit(action_key, description))
            row.addWidget(go_btn)

        container = QWidget()
        container.setLayout(row)
        self.actions_layout.addWidget(container)


class PipelineWidget(QScrollArea):
    """Main pipeline progress widget.

    Shows progress through the ROM reverse engineering pipeline:
    Discover → Classify → Document → Validate → Edit → Build

    Each stage shows:
    - Progress percentage
    - Blocking issues
    - Actionable work items (clickable)

    Signals:
        navigate_to_address: Request navigation to a specific address
        show_unclassified: Request to show unclassified regions
        show_undocumented: Request to show undocumented functions
        show_ai_review: Request to show AI annotation review
        show_validation_errors: Request to show validation errors
        show_patches: Request to show patch editor
        show_build: Request to show build panel
    """

    navigate_to_address = Signal(int)
    action_requested = Signal(str, object)  # (action_type, data)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._setup_ui()
        self._stages: dict[PipelineStage, StageWidget] = {}
        self._create_stages()
        ThemeManager.instance().theme_changed.connect(self._apply_theme)
        self._apply_theme()

    def _apply_theme(self) -> None:
        theme = ThemeManager.instance().colors
        self.setStyleSheet(f"background: {theme.background};")
        if hasattr(self, "_header"):
            self._header.setStyleSheet(f"""
                color: {theme.muted_foreground};
                font-size: 11px;
                font-weight: bold;
                padding: 4px;
            """)

    def _setup_ui(self):
        self.setWidgetResizable(True)
        self.setFrameShape(QFrame.NoFrame)

        # Container
        container = QWidget()
        self.setWidget(container)

        self._layout = QVBoxLayout(container)
        self._layout.setContentsMargins(8, 8, 8, 8)
        self._layout.setSpacing(8)

        # Header
        self._header = QLabel("PIPELINE PROGRESS")
        self._layout.addWidget(self._header)

    def _create_stages(self):
        """Create widgets for each pipeline stage."""
        for stage in PipelineStage:
            widget = StageWidget(stage)
            widget.action_clicked.connect(self._on_action_clicked)
            self._stages[stage] = widget
            self._layout.addWidget(widget)

        self._layout.addStretch()

    def _on_action_clicked(self, action_key: str, data: object):
        """Forward action clicks."""
        self.action_requested.emit(action_key, data)

    def update_status(self, status: StageStatus):
        """Update the status for a specific stage."""
        if status.stage in self._stages:
            self._stages[status.stage].set_status(status)

    def update_all_statuses(self, statuses: List[StageStatus]):
        """Update all stage statuses at once."""
        for status in statuses:
            self.update_status(status)

    # ------------------------------------------------------------------
    # Per-stage convenience wrappers — called from MainWindow's
    # _update_pipeline_progress() helpers.  Preserving these as stable
    # entry points keeps the MainWindow code simple and means the stage
    # heuristics (blocking issues, action items) live next to the widget
    # that renders them.
    # ------------------------------------------------------------------

    def update_discover(self, entry_points: int, total_expected: int = 0):
        """Update Discover stage status."""
        if total_expected > 0:
            progress = min(1.0, entry_points / total_expected)
        else:
            progress = 1.0 if entry_points > 0 else 0.0

        status = StageStatus(
            stage=PipelineStage.DISCOVER,
            progress=progress,
            total_items=total_expected,
            completed_items=entry_points,
        )

        if entry_points > 0:
            status.action_items.append(
                (f"{entry_points} entry points found", "view_entry_points", entry_points)
            )
        else:
            status.blocking_issues.append("No entry points detected")
            status.action_items.append(("Run auto-detection", "auto_detect", None))

        self._stages[PipelineStage.DISCOVER].set_status(status)

    def update_classify(self, classified_bytes: int, total_bytes: int,
                        unclassified_regions: List[tuple] = None):
        """Update Classify stage status."""
        progress = classified_bytes / total_bytes if total_bytes > 0 else 0.0

        status = StageStatus(
            stage=PipelineStage.CLASSIFY,
            progress=progress,
            total_items=total_bytes,
            completed_items=classified_bytes,
        )

        unclassified = total_bytes - classified_bytes
        if unclassified > 0:
            kb = unclassified / 1024
            region_count = len(unclassified_regions) if unclassified_regions else 0
            status.action_items.append(
                (f"{region_count} unclassified regions ({kb:.1f} KB)",
                 "view_unclassified", region_count)
            )

        self._stages[PipelineStage.CLASSIFY].set_status(status)

    def update_document(self, documented_funcs: int, total_funcs: int,
                        ai_pending_review: int = 0,
                        undocumented: List[tuple] = None):
        """Update Document stage status."""
        progress = documented_funcs / total_funcs if total_funcs > 0 else 0.0

        status = StageStatus(
            stage=PipelineStage.DOCUMENT,
            progress=progress,
            total_items=total_funcs,
            completed_items=documented_funcs,
        )

        if ai_pending_review > 0:
            status.action_items.append(
                ("AI annotations pending review", "review_ai", ai_pending_review)
            )

        undoc_count = total_funcs - documented_funcs
        if undoc_count > 0:
            status.action_items.append(
                ("Functions without documentation", "view_undocumented", undoc_count)
            )

        self._stages[PipelineStage.DOCUMENT].set_status(status)

    def update_validate(self, passed: int, total: int,
                        failures: List[tuple] = None):
        """Update Validate stage status."""
        progress = passed / total if total > 0 else 0.0

        status = StageStatus(
            stage=PipelineStage.VALIDATE,
            progress=progress,
            total_items=total,
            completed_items=passed,
        )

        failed = total - passed
        if failed > 0:
            status.blocking_issues.append(f"{failed} validation failures")
            status.action_items.append(
                ("View validation errors", "view_validation", failed)
            )
        elif total == 0:
            status.action_items.append(("Run validation", "run_validation", None))

        self._stages[PipelineStage.VALIDATE].set_status(status)

    def update_edit(self, patches: int = 0, has_constraints: bool = False):
        """Update Edit stage status."""
        progress = 1.0 if patches > 0 else 0.0

        status = StageStatus(
            stage=PipelineStage.EDIT,
            progress=progress,
        )

        if patches > 0:
            status.action_items.append(
                (f"{patches} patches defined", "view_patches", patches)
            )
        else:
            status.action_items.append(("No patches (optional)", "create_patch", None))

        if has_constraints:
            status.action_items.append(("Constraints loaded", "view_constraints", None))

        self._stages[PipelineStage.EDIT].set_status(status)

    def update_build(self, can_build: bool,
                     last_build_success: Optional[bool] = None):
        """Update Build stage status."""
        if last_build_success is True:
            progress = 1.0
        else:
            progress = 0.0

        status = StageStatus(
            stage=PipelineStage.BUILD,
            progress=progress,
        )

        if not can_build:
            status.blocking_issues.append("Complete validation before building")
        elif last_build_success is None:
            status.action_items.append(("Ready to build", "build_rom", None))
        elif last_build_success:
            status.action_items.append(("Build successful", "view_build", None))
        else:
            status.blocking_issues.append("Last build failed")
            status.action_items.append(("View build errors", "view_build", None))

        self._stages[PipelineStage.BUILD].set_status(status)

    def update_all_from_rom(self, rom_info: dict):
        """Update all stages from a ROM info dictionary."""
        self.update_discover(
            rom_info.get('entry_points', 0),
            rom_info.get('expected_entry_points', 0),
        )
        self.update_classify(
            rom_info.get('classified_bytes', 0),
            rom_info.get('total_bytes', 0),
            rom_info.get('unclassified_regions', []),
        )
        self.update_document(
            rom_info.get('documented_functions', 0),
            rom_info.get('total_functions', 0),
            rom_info.get('ai_pending_review', 0),
            rom_info.get('undocumented_functions', []),
        )
        self.update_validate(
            rom_info.get('validation_passed', 0),
            rom_info.get('validation_total', 0),
            rom_info.get('validation_failures', []),
        )
        self.update_edit(
            rom_info.get('patches', 0),
            rom_info.get('has_constraints', False),
        )
        self.update_build(
            rom_info.get('can_build', False),
            rom_info.get('last_build_success', None),
        )
