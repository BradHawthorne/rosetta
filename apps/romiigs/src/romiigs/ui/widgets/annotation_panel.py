"""AI Annotation panel widget for ROM Explorer.

Provides:
- Annotation trigger controls (selected range, component, full ROM)
- Progress display during annotation
- Review workflow (accept/edit/reject per-instruction)
- Ollama configuration
"""

import asyncio
from typing import Optional, TYPE_CHECKING

from PySide6.QtWidgets import (
    QWidget,
    QVBoxLayout,
    QHBoxLayout,
    QPushButton,
    QProgressBar,
    QLabel,
    QComboBox,
    QGroupBox,
    QLineEdit,
    QMessageBox,
    QTableWidget,
    QTableWidgetItem,
    QHeaderView,
    QDialog,
    QDialogButtonBox,
    QFormLayout,
    QTextEdit,
    QCheckBox,
    QSlider,
    QSpinBox,
)
from PySide6.QtCore import Qt, Signal, Slot, QThread, QObject
from PySide6.QtGui import QColor, QPainter, QPainterPath, QBrush

from romiigs.ui.themes import ThemeManager, ThemeColors

if TYPE_CHECKING:
    from ...core.ai_annotation import (
        AnnotationEngine,
        AnnotationRequest,
        AnnotationProgress,
        AnnotationResult,
    )
    from ...core.ai_context_enhancer import UserFeedbackStore


class AnnotationWorker(QObject):
    """Worker that runs annotation in a background thread."""

    progress_updated = Signal(object)  # AnnotationProgress
    chunk_completed = Signal(object)  # AnnotationResult
    finished = Signal(list)  # list[AnnotationResult]
    error = Signal(str)

    def __init__(
        self,
        engine: "AnnotationEngine",
        start_addr: int,
        end_addr: int,
        component_name: str = "",
        resume_session_id: Optional[str] = None,
    ):
        super().__init__()
        self._engine = engine
        self._start_addr = start_addr
        self._end_addr = end_addr
        self._component_name = component_name
        self._resume_session_id = resume_session_id

    @Slot()
    def run(self):
        """Execute annotation in asyncio event loop."""
        try:
            loop = asyncio.new_event_loop()
            asyncio.set_event_loop(loop)

            def progress_callback(progress):
                self.progress_updated.emit(progress)

            results = loop.run_until_complete(
                self._engine.annotate_range(
                    self._start_addr,
                    self._end_addr,
                    self._component_name,
                    progress_callback,
                    resume_session_id=self._resume_session_id,
                )
            )

            self.finished.emit(results)
            loop.close()

        except Exception as e:
            self.error.emit(str(e))


class AnnotationReviewDialog(QDialog):
    """Dialog for reviewing AI-generated annotations."""

    annotation_accepted = Signal(int, str)  # address, comment
    annotation_rejected = Signal(int)  # address
    annotation_edited = Signal(int, str)  # address, new_comment
    section_header_accepted = Signal(int, str)  # address, header text
    file_header_accepted = Signal(str)  # file header text
    all_annotations_accepted = Signal(dict)  # {address: comment} - bulk accept
    all_section_headers_accepted = Signal(dict)  # {address: header} - bulk section headers
    all_file_headers_accepted = Signal(list)  # [headers] - bulk file headers

    def __init__(
        self,
        results: list["AnnotationResult"],
        parent=None,
        feedback_store: "UserFeedbackStore" = None,
        rom_checksum: str = "",
    ):
        super().__init__(parent)
        self._results = results
        self._feedback_store = feedback_store
        self._rom_checksum = rom_checksum
        self._section_headers: dict[int, str] = {}  # Collect all section headers
        self._file_headers: list[str] = []  # Collect file headers
        self.setWindowTitle("Review AI Annotations")
        self.resize(900, 650)
        self._setup_ui()

    def _setup_ui(self):
        from PySide6.QtGui import QColor, QBrush
        from PySide6.QtWidgets import QScrollArea, QSizePolicy

        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)

        # Summary with confidence info and validation issues
        total = sum(len(r.annotations) for r in self._results)
        avg_conf = sum(r.confidence for r in self._results) / len(self._results) if self._results else 0
        total_issues = sum(len(r.validation_issues) for r in self._results)

        summary_text = (
            f"Generated {total} annotations (avg confidence: {avg_conf:.0%}). "
            "Yellow rows have lower confidence - review carefully."
        )
        if total_issues > 0:
            summary_text += f"\n{total_issues} quality issues detected - hover over comments for details."

        summary_label = QLabel(summary_text)
        summary_label.setWordWrap(True)
        layout.addWidget(summary_label)

        # Build validation issues lookup by address
        self._issues_by_addr: dict[int, list] = {}
        for result in self._results:
            for issue in result.validation_issues:
                addr = issue.address
                if addr not in self._issues_by_addr:
                    self._issues_by_addr[addr] = []
                self._issues_by_addr[addr].append(issue)

        # Collect section headers and file headers from results
        for result in self._results:
            self._section_headers.update(result.section_headers)
            if result.file_header and result.file_header not in self._file_headers:
                self._file_headers.append(result.file_header)

        # Section headers group (collapsible)
        if self._section_headers or self._file_headers:
            headers_group = QGroupBox(
                f"Section Headers ({len(self._section_headers)}) & File Headers ({len(self._file_headers)})"
            )
            headers_group.setCheckable(True)
            headers_group.setChecked(False)  # Collapsed by default
            headers_layout = QVBoxLayout(headers_group)

            # File headers
            if self._file_headers:
                file_label = QLabel("<b>File Headers:</b>")
                headers_layout.addWidget(file_label)
                for header in self._file_headers[:2]:  # Show up to 2
                    # Truncate long headers for display
                    display_text = header[:200] + "..." if len(header) > 200 else header
                    text_edit = QTextEdit()
                    text_edit.setPlainText(display_text)
                    text_edit.setMaximumHeight(60)
                    text_edit.setReadOnly(True)
                    headers_layout.addWidget(text_edit)

            # Section headers
            if self._section_headers:
                theme = ThemeManager.instance().colors
                section_label = QLabel("<b>Section Headers:</b>")
                headers_layout.addWidget(section_label)
                for addr, header in sorted(self._section_headers.items())[:10]:  # Show up to 10
                    header_line = QLabel(f"${addr:06X}: {header[:80]}")
                    header_line.setStyleSheet(
                        f"color: {theme.info}; margin-left: 10px;"
                    )
                    headers_layout.addWidget(header_line)
                if len(self._section_headers) > 10:
                    more_label = QLabel(f"... and {len(self._section_headers) - 10} more")
                    more_label.setStyleSheet(f"color: {theme.muted_foreground};")
                    headers_layout.addWidget(more_label)

            layout.addWidget(headers_group)

        # Table with confidence column - enable scrolling
        self._table = QTableWidget()
        self._table.setColumnCount(5)
        self._table.setHorizontalHeaderLabels(
            ["Address", "Conf", "Instruction", "AI Comment", "Action"]
        )
        self._table.horizontalHeader().setSectionResizeMode(
            3, QHeaderView.ResizeMode.Stretch
        )
        self._table.setColumnWidth(0, 80)   # Address
        self._table.setColumnWidth(1, 50)   # Confidence column narrow
        self._table.setColumnWidth(2, 150)  # Instruction
        self._table.setColumnWidth(4, 180)  # Action buttons

        # Enable scrolling and proper sizing
        self._table.setVerticalScrollMode(QTableWidget.ScrollMode.ScrollPerPixel)
        self._table.setHorizontalScrollMode(QTableWidget.ScrollMode.ScrollPerPixel)
        self._table.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Expanding)
        self._table.setMinimumHeight(300)

        # Colors for confidence levels
        low_conf_bg = QBrush(QColor(255, 255, 200))  # Light yellow for low confidence
        high_conf_bg = QBrush(QColor(200, 255, 200))  # Light green for high confidence

        # Populate table
        row = 0
        for result in self._results:
            confidence = result.confidence
            is_low_conf = confidence < 0.7

            for addr, comment in sorted(result.annotations.items()):
                self._table.insertRow(row)

                # Address
                addr_item = QTableWidgetItem(f"${addr:06X}")
                self._table.setItem(row, 0, addr_item)

                # Confidence indicator
                conf_item = QTableWidgetItem(f"{confidence:.0%}")
                conf_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)
                if is_low_conf:
                    conf_item.setBackground(low_conf_bg)
                else:
                    conf_item.setBackground(high_conf_bg)
                self._table.setItem(row, 1, conf_item)

                # Instruction text
                instruction_text = result.instructions.get(addr, "")
                self._table.setItem(row, 2, QTableWidgetItem(instruction_text))

                # Comment with validation issue tooltip
                comment_item = QTableWidgetItem(comment)
                if is_low_conf:
                    comment_item.setBackground(low_conf_bg)

                # Add validation issue tooltip if any
                issues = self._issues_by_addr.get(addr, [])
                if issues:
                    issue_bg = QBrush(QColor(255, 220, 200))  # Light orange for issues
                    comment_item.setBackground(issue_bg)
                    tooltip_lines = [f"Quality issues ({len(issues)}):"]
                    for issue in issues[:5]:  # Limit to 5
                        severity_icon = "⚠️" if issue.severity == "warning" else "ℹ️"
                        tooltip_lines.append(f"{severity_icon} {issue.message}")
                        if issue.suggestion:
                            tooltip_lines.append(f"   → {issue.suggestion}")
                    if len(issues) > 5:
                        tooltip_lines.append(f"... and {len(issues) - 5} more")
                    comment_item.setToolTip("\n".join(tooltip_lines))

                self._table.setItem(row, 3, comment_item)

                # Action buttons container
                action_widget = QWidget()
                action_layout = QHBoxLayout(action_widget)
                action_layout.setContentsMargins(2, 2, 2, 2)

                accept_btn = QPushButton("Accept")
                accept_btn.setProperty("address", addr)
                accept_btn.setProperty("comment", comment)
                accept_btn.setProperty("row", row)
                accept_btn.clicked.connect(self._on_accept)

                edit_btn = QPushButton("Edit")
                edit_btn.setProperty("address", addr)
                edit_btn.setProperty("comment", comment)
                edit_btn.setProperty("row", row)
                edit_btn.clicked.connect(self._on_edit)

                reject_btn = QPushButton("Reject")
                reject_btn.setProperty("address", addr)
                reject_btn.setProperty("row", row)
                reject_btn.clicked.connect(self._on_reject)

                action_layout.addWidget(accept_btn)
                action_layout.addWidget(edit_btn)
                action_layout.addWidget(reject_btn)
                self._table.setCellWidget(row, 4, action_widget)

                row += 1

        layout.addWidget(self._table, 1)  # Give table stretch priority

        # Bulk actions
        bulk_layout = QHBoxLayout()
        self._accept_all_btn = QPushButton("Accept All")
        self._accept_all_btn.clicked.connect(self._accept_all)
        self._reject_all_btn = QPushButton("Reject All")
        self._reject_all_btn.clicked.connect(self._reject_all)
        bulk_layout.addWidget(self._accept_all_btn)
        bulk_layout.addWidget(self._reject_all_btn)
        bulk_layout.addStretch()
        layout.addLayout(bulk_layout)

        # Dialog buttons
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Close)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def _on_accept(self):
        btn = self.sender()
        addr = btn.property("address")
        comment = btn.property("comment")
        self.annotation_accepted.emit(addr, comment)
        # Visual feedback
        btn.setEnabled(False)
        btn.setText("Accepted")

    def _on_reject(self):
        btn = self.sender()
        addr = btn.property("address")
        self.annotation_rejected.emit(addr)
        # Visual feedback
        btn.setEnabled(False)
        btn.setText("Rejected")

    def _on_edit(self):
        """Open edit dialog for an annotation."""
        btn = self.sender()
        addr = btn.property("address")
        original_comment = btn.property("comment")
        row = btn.property("row")

        # Simple edit dialog
        dialog = QDialog(self)
        dialog.setWindowTitle(f"Edit Annotation at ${addr:06X}")
        dialog.resize(500, 150)

        layout = QVBoxLayout(dialog)
        layout.addWidget(QLabel("Edit the annotation comment:"))

        text_edit = QTextEdit()
        text_edit.setPlainText(original_comment)
        text_edit.setMaximumHeight(80)
        layout.addWidget(text_edit)

        buttons = QDialogButtonBox(
            QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel
        )
        buttons.accepted.connect(dialog.accept)
        buttons.rejected.connect(dialog.reject)
        layout.addWidget(buttons)

        if dialog.exec() == QDialog.DialogCode.Accepted:
            new_comment = text_edit.toPlainText().strip()
            if new_comment and new_comment != original_comment:
                # Update table - column 3 is "AI Comment"
                self._table.setItem(row, 3, QTableWidgetItem(new_comment))
                # Emit edited signal
                self.annotation_edited.emit(addr, new_comment)
                # Visual feedback
                btn.setEnabled(False)
                btn.setText("Edited")

    def _accept_all(self):
        """Accept all annotations - uses bulk operations to avoid per-item overhead."""
        # Disable buttons
        self._accept_all_btn.setEnabled(False)
        self._reject_all_btn.setEnabled(False)
        self._accept_all_btn.setText("Accepting...")

        # Collect all annotations
        all_annotations = {}
        for result in self._results:
            all_annotations.update(result.annotations)

        # Emit ALL annotations in one signal for bulk apply
        if all_annotations:
            self.all_annotations_accepted.emit(all_annotations)

        # Bulk store feedback (single file I/O operation)
        if self._feedback_store and self._rom_checksum and all_annotations:
            from ...core.ai_context_enhancer import UserFeedback
            feedbacks = [
                UserFeedback(
                    address=addr,
                    original_annotation=comment,
                    action="accepted",
                )
                for addr, comment in all_annotations.items()
            ]
            self._feedback_store.store_feedback_bulk(self._rom_checksum, feedbacks)

        # Accept section headers (emit bulk signal)
        if self._section_headers:
            self.all_section_headers_accepted.emit(self._section_headers)

        # Accept file headers (emit bulk signal)
        if self._file_headers:
            self.all_file_headers_accepted.emit(self._file_headers)

        self.accept()

    def _reject_all(self):
        """Reject all annotations - uses bulk operations."""
        # Disable buttons
        self._accept_all_btn.setEnabled(False)
        self._reject_all_btn.setEnabled(False)
        self._reject_all_btn.setText("Rejecting...")

        # Collect all annotations for feedback storage
        all_annotations = {}
        for result in self._results:
            all_annotations.update(result.annotations)

        # Bulk store rejection feedback (single file I/O operation)
        if self._feedback_store and self._rom_checksum and all_annotations:
            from ...core.ai_context_enhancer import UserFeedback
            feedbacks = [
                UserFeedback(
                    address=addr,
                    original_annotation=comment,
                    action="rejected",
                )
                for addr, comment in all_annotations.items()
            ]
            self._feedback_store.store_feedback_bulk(self._rom_checksum, feedbacks)

        self.reject()


class OllamaConfigDialog(QDialog):
    """Dialog for configuring Ollama connection and quality thresholds."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Configure AI Annotation")
        self.resize(500, 350)
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)

        # Connection settings group
        conn_group = QGroupBox("Ollama Connection")
        form = QFormLayout(conn_group)

        self._host_edit = QLineEdit("http://localhost:11434")
        form.addRow("Host:", self._host_edit)

        self._model_edit = QLineEdit("gemini-3-flash-preview:cloud")
        form.addRow("Model:", self._model_edit)

        self._api_key_edit = QLineEdit()
        self._api_key_edit.setEchoMode(QLineEdit.EchoMode.Password)
        self._api_key_edit.setPlaceholderText("Optional - for cloud only")
        form.addRow("API Key:", self._api_key_edit)

        # Test connection button
        test_btn = QPushButton("Test Connection")
        test_btn.clicked.connect(self._test_connection)
        form.addRow("", test_btn)

        self._status_label = QLabel("")
        form.addRow("", self._status_label)

        layout.addWidget(conn_group)

        # Quality thresholds group
        quality_group = QGroupBox("Quality Thresholds")
        quality_layout = QFormLayout(quality_group)

        # Minimum confidence slider
        min_conf_layout = QHBoxLayout()
        self._min_conf_slider = QSlider(Qt.Orientation.Horizontal)
        self._min_conf_slider.setRange(0, 100)
        self._min_conf_slider.setValue(50)
        self._min_conf_slider.setTickPosition(QSlider.TickPosition.TicksBelow)
        self._min_conf_slider.setTickInterval(10)
        self._min_conf_label = QLabel("50%")
        self._min_conf_slider.valueChanged.connect(
            lambda v: self._min_conf_label.setText(f"{v}%")
        )
        min_conf_layout.addWidget(self._min_conf_slider)
        min_conf_layout.addWidget(self._min_conf_label)
        quality_layout.addRow("Min confidence:", min_conf_layout)

        # Low confidence threshold slider
        low_conf_layout = QHBoxLayout()
        self._low_conf_slider = QSlider(Qt.Orientation.Horizontal)
        self._low_conf_slider.setRange(0, 100)
        self._low_conf_slider.setValue(70)
        self._low_conf_slider.setTickPosition(QSlider.TickPosition.TicksBelow)
        self._low_conf_slider.setTickInterval(10)
        self._low_conf_label = QLabel("70%")
        self._low_conf_slider.valueChanged.connect(
            lambda v: self._low_conf_label.setText(f"{v}%")
        )
        low_conf_layout.addWidget(self._low_conf_slider)
        low_conf_layout.addWidget(self._low_conf_label)
        quality_layout.addRow("Review threshold:", low_conf_layout)

        # Help text
        help_text = QLabel(
            "• Min confidence: Skip annotations below this\n"
            "• Review threshold: Flag for review below this"
        )
        help_text.setStyleSheet("color: gray; font-size: 10px;")
        quality_layout.addRow("", help_text)

        layout.addWidget(quality_group)

        layout.addStretch()

        # Dialog buttons
        buttons = QDialogButtonBox(
            QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel
        )
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def _test_connection(self):
        """Test the Ollama connection."""
        self._status_label.setText("Testing...")
        self._status_label.repaint()

        try:
            import ollama

            client = ollama.Client(host=self._host_edit.text())
            models = client.list()
            model_names = [m.model for m in models.models] if models.models else []
            self._status_label.setText(
                f"Connected. {len(model_names)} models available."
            )
        except ImportError:
            self._status_label.setText("Error: ollama package not installed")
        except Exception as e:
            self._status_label.setText(f"Error: {str(e)[:50]}")

    def get_config(self) -> dict:
        """Get the configuration values."""
        return {
            "host": self._host_edit.text(),
            "model": self._model_edit.text(),
            "api_key": self._api_key_edit.text() or None,
            "min_confidence": self._min_conf_slider.value() / 100.0,
            "low_confidence_threshold": self._low_conf_slider.value() / 100.0,
        }

    def set_config(self, config: dict):
        """Set configuration values."""
        if "host" in config:
            self._host_edit.setText(config["host"])
        if "model" in config:
            self._model_edit.setText(config["model"])
        if "api_key" in config and config["api_key"]:
            self._api_key_edit.setText(config["api_key"])
        if "min_confidence" in config:
            self._min_conf_slider.setValue(int(config["min_confidence"] * 100))
        if "low_confidence_threshold" in config:
            self._low_conf_slider.setValue(int(config["low_confidence_threshold"] * 100))

    @staticmethod
    def get_config_path():
        """Get the path to the persisted config file."""
        from pathlib import Path
        config_dir = Path.home() / ".romiigs"
        config_dir.mkdir(parents=True, exist_ok=True)
        return config_dir / "ai_config.json"

    @classmethod
    def load_saved_config(cls) -> dict:
        """Load previously saved config from disk."""
        import json
        path = cls.get_config_path()
        if not path.exists():
            return {}
        try:
            with open(path, 'r', encoding='utf-8') as f:
                return json.load(f)
        except Exception:
            return {}

    @classmethod
    def save_config_to_disk(cls, config: dict) -> bool:
        """Save config to disk for persistence.

        Note: API key is excluded from saved config for security.
        Users must re-enter API key each session.

        Returns:
            True if save succeeded, False otherwise.
        """
        import json
        import logging
        path = cls.get_config_path()
        try:
            # Don't save API key for security
            save_config = {k: v for k, v in config.items() if k != "api_key"}
            with open(path, 'w', encoding='utf-8') as f:
                json.dump(save_config, f, indent=2)
            return True
        except Exception as e:
            logging.getLogger(__name__).warning(f"Failed to save AI config: {e}")
            return False


class ResumeSessionDialog(QDialog):
    """Dialog for selecting a session checkpoint to resume."""

    def __init__(self, checkpoints: list[dict], parent=None):
        super().__init__(parent)
        self._checkpoints = checkpoints
        self._selected_session_id: Optional[str] = None
        self.setWindowTitle("Resume Annotation Session")
        self.resize(600, 300)
        self._setup_ui()

    def _setup_ui(self):
        layout = QVBoxLayout(self)

        layout.addWidget(QLabel("Select a session to resume:"))

        self._table = QTableWidget()
        self._table.setColumnCount(5)
        self._table.setHorizontalHeaderLabels(
            ["Session", "Range", "Progress", "Status", "Time"]
        )
        self._table.setSelectionBehavior(QTableWidget.SelectionBehavior.SelectRows)
        self._table.setSelectionMode(QTableWidget.SelectionMode.SingleSelection)
        self._table.horizontalHeader().setSectionResizeMode(
            QHeaderView.ResizeMode.Stretch
        )

        for i, cp in enumerate(self._checkpoints):
            self._table.insertRow(i)

            # Session ID
            self._table.setItem(i, 0, QTableWidgetItem(cp["session_id"]))

            # Address range
            range_text = f"${cp['start_address']:06X}-${cp['end_address']:06X}"
            if cp.get("component_name"):
                range_text += f" ({cp['component_name']})"
            self._table.setItem(i, 1, QTableWidgetItem(range_text))

            # Progress
            progress = f"{cp['completed_chunks']}/{cp['total_chunks']} ({cp['progress_percent']:.0f}%)"
            self._table.setItem(i, 2, QTableWidgetItem(progress))

            # Status
            self._table.setItem(i, 3, QTableWidgetItem(cp["status"]))

            # Timestamp
            timestamp = cp.get("timestamp", "")[:19].replace("T", " ")
            self._table.setItem(i, 4, QTableWidgetItem(timestamp))

        layout.addWidget(self._table)

        # Buttons
        btn_layout = QHBoxLayout()

        delete_btn = QPushButton("Delete Selected")
        delete_btn.clicked.connect(self._on_delete)
        btn_layout.addWidget(delete_btn)

        btn_layout.addStretch()

        buttons = QDialogButtonBox(
            QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel
        )
        buttons.accepted.connect(self._on_accept)
        buttons.rejected.connect(self.reject)
        btn_layout.addWidget(buttons)

        layout.addLayout(btn_layout)

    def _on_accept(self):
        """Accept selection."""
        selected = self._table.currentRow()
        if selected >= 0 and selected < len(self._checkpoints):
            self._selected_session_id = self._checkpoints[selected]["session_id"]
            self.accept()

    def _on_delete(self):
        """Delete selected checkpoint."""
        selected = self._table.currentRow()
        if selected >= 0 and selected < len(self._checkpoints):
            cp = self._checkpoints[selected]
            reply = QMessageBox.question(
                self,
                "Delete Checkpoint",
                f"Delete session {cp['session_id']}?",
                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
            )
            if reply == QMessageBox.StandardButton.Yes:
                # Signal deletion needed - parent will handle
                self._checkpoints.pop(selected)
                self._table.removeRow(selected)

    def get_selected_session_id(self) -> Optional[str]:
        """Get the selected session ID."""
        return self._selected_session_id


class AIProgressBar(QWidget):
    """Custom progress bar matching Pipeline widget style."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self._progress = 0.0
        self._color = QColor(63, 185, 80)  # Green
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

        # Background
        bg_path = QPainterPath()
        bg_path.addRoundedRect(0, 0, self.width(), self.height(), 4, 4)
        painter.fillPath(bg_path, QBrush(QColor(45, 50, 58)))

        # Progress
        if self._progress > 0:
            prog_width = self.width() * self._progress
            prog_path = QPainterPath()
            prog_path.addRoundedRect(0, 0, prog_width, self.height(), 4, 4)
            painter.fillPath(prog_path, QBrush(self._color))


class BankStatus:
    """Status enum for bank annotation progress."""
    PENDING = "pending"
    IN_PROGRESS = "in_progress"
    COMPLETE = "complete"
    ERROR = "error"
    SKIPPED = "skipped"


class BankProgressRow(QWidget):
    """Single bank progress row showing bank ID, progress bar, and status."""

    STATUS_ICONS = {
        BankStatus.PENDING: "○",
        BankStatus.IN_PROGRESS: "◐",
        BankStatus.COMPLETE: "✓",
        BankStatus.ERROR: "✗",
        BankStatus.SKIPPED: "—",
    }

    @classmethod
    def _status_colors(cls) -> dict:
        """Return status→QColor map from the current theme."""
        t = ThemeManager.instance().colors
        return {
            BankStatus.PENDING: QColor(t.muted_foreground),
            BankStatus.IN_PROGRESS: QColor(t.link),
            BankStatus.COMPLETE: QColor(t.success),
            BankStatus.ERROR: QColor(t.error),
            BankStatus.SKIPPED: QColor(t.muted_foreground),
        }

    def __init__(self, bank_id: int, parent=None):
        super().__init__(parent)
        self._bank_id = bank_id
        self._status = BankStatus.PENDING
        self._progress = 0.0
        self._annotation_count = 0
        self._setup_ui()
        ThemeManager.instance().theme_changed.connect(self._update_display)

    def _setup_ui(self):
        layout = QHBoxLayout(self)
        layout.setContentsMargins(0, 2, 0, 2)
        layout.setSpacing(8)

        # Bank label
        self._bank_label = QLabel(f"Bank ${self._bank_id:02X}")
        layout.addWidget(self._bank_label)

        # Progress bar
        self._progress_bar = AIProgressBar()
        self._progress_bar.setFixedHeight(6)
        layout.addWidget(self._progress_bar, 1)

        # Percentage / count label
        self._info_label = QLabel("—")
        self._info_label.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
        layout.addWidget(self._info_label)

        # Status icon
        self._status_label = QLabel(self.STATUS_ICONS[BankStatus.PENDING])
        self._status_label.setAlignment(Qt.AlignCenter)
        layout.addWidget(self._status_label)

        self._update_display()

    def set_status(self, status: str, progress: float = 0.0, annotation_count: int = 0):
        """Update the bank's annotation status."""
        self._status = status
        self._progress = max(0.0, min(1.0, progress))
        self._annotation_count = annotation_count
        self._update_display()

    def _update_display(self):
        """Update all visual elements based on current state."""
        theme = ThemeManager.instance().colors
        status_colors = self._status_colors()
        color = status_colors.get(self._status, status_colors[BankStatus.PENDING])
        icon = self.STATUS_ICONS.get(self._status, "○")

        # Update progress bar
        self._progress_bar.set_progress(self._progress, color)

        # Update info label
        if self._status == BankStatus.PENDING:
            self._info_label.setText("—")
        elif self._status == BankStatus.IN_PROGRESS:
            self._info_label.setText(f"{int(self._progress * 100)}%")
        elif self._status == BankStatus.COMPLETE:
            if self._annotation_count > 0:
                self._info_label.setText(f"{self._annotation_count:,}")
            else:
                self._info_label.setText("100%")
        elif self._status == BankStatus.ERROR:
            self._info_label.setText("Error")
        else:
            self._info_label.setText("—")

        self._info_label.setStyleSheet(
            f"color: {theme.muted_foreground}; font-size: 10px; min-width: 50px;"
        )

        # Update status icon
        self._status_label.setText(icon)
        self._status_label.setStyleSheet(
            f"color: {color.name()}; font-size: 12px; min-width: 16px;"
        )

        # Highlight current bank
        if self._status == BankStatus.IN_PROGRESS:
            self._bank_label.setStyleSheet(
                f"color: {theme.link}; font-size: 10px; font-weight: bold; min-width: 55px;"
            )
        else:
            self._bank_label.setStyleSheet(
                f"color: {theme.foreground}; font-size: 10px; font-weight: bold; min-width: 55px;"
            )


class AnnotationPanel(QWidget):
    """Panel for AI annotation controls and status.

    Provides a unified interface for AI-assisted ROM annotation including:
    - One-click actions matching Tools > AI Annotation menu
    - Progress display during annotation
    - Session management (resume interrupted sessions)
    - Learning statistics from user feedback
    """

    annotations_applied = Signal(dict)  # {address: comment}
    section_headers_applied = Signal(dict)  # {address: header text} - bulk section headers
    section_header_applied = Signal(int, str)  # (address, header text)
    file_headers_applied = Signal(list)  # [header1, header2, ...] - file-level headers
    annotation_requested = Signal()  # Request main window to start annotation
    annotate_component_requested = Signal()  # Request component annotation
    annotate_full_rom_requested = Signal()  # Request full ROM annotation
    load_annotations_requested = Signal()  # Request to load saved annotations
    review_completed = Signal(bool)  # True if annotations were accepted, False if rejected/closed
    address_selected = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._engine: Optional["AnnotationEngine"] = None
        self._worker_thread: Optional[QThread] = None
        self._feedback_store: Optional["UserFeedbackStore"] = None
        self._rom_checksum: str = ""
        self._pending_annotations: dict[int, str] = {}  # Store annotations for feedback
        self._resume_session_id: Optional[str] = None  # For resuming interrupted sessions
        self._rom_loaded: bool = False
        # Load saved config or use defaults
        saved_config = OllamaConfigDialog.load_saved_config()
        self._config = {
            "host": saved_config.get("host", "http://localhost:11434"),
            "model": saved_config.get("model", "gemini-3-flash-preview:cloud"),
            "api_key": None,  # Never persist API key
            "min_confidence": saved_config.get("min_confidence", 0.5),
            "low_confidence_threshold": saved_config.get("low_confidence_threshold", 0.7),
        }
        # Action buttons collect their color role so _apply_theme can
        # re-style them when the theme changes.
        self._action_buttons: list[tuple[QPushButton, str]] = []
        self._setup_ui()
        ThemeManager.instance().theme_changed.connect(self._apply_theme)
        self._apply_theme()

    @property
    def pending_review_count(self) -> int:
        """Number of AI annotations awaiting user review/feedback.

        Read by the main window's pipeline-progress and status-chip
        updaters; backed by the same dict the feedback flow populates.
        """
        return len(self._pending_annotations)

    def _apply_theme(self) -> None:
        """Re-apply all stylesheets from the current theme."""
        theme = ThemeManager.instance().colors
        # Scroll area + descriptive header are created in _setup_ui;
        # cache references to the ones we need to re-style.
        for frame_name in ("_desc_frame", "_actions_frame", "_progress_frame",
                           "_bank_progress_frame", "_session_frame"):
            frame = getattr(self, frame_name, None)
            if frame is not None:
                frame.setStyleSheet(
                    f"QFrame {{ background: {theme.card_background}; "
                    f"border-radius: 6px; }}"
                )
        if hasattr(self, "_scroll"):
            self._scroll.setStyleSheet(f"background: {theme.background};")
        if hasattr(self, "_main_header"):
            self._main_header.setStyleSheet(
                f"color: {theme.muted_foreground}; font-size: 11px; "
                "font-weight: bold; padding: 4px;"
            )
        if hasattr(self, "_desc_label"):
            self._desc_label.setStyleSheet(
                f"color: {theme.foreground}; font-size: 10px;"
            )
            # Rebuild the WHY/HOW HTML with current theme colors.
            self._desc_label.setText(
                f"<b style='color: {theme.success};'>WHY:</b> Manual annotation of 256KB ROM is impractical. "
                "AI generates human-readable comments explaining what each instruction does and why.<br><br>"
                f"<b style='color: {theme.link};'>HOW:</b> LLM analyzes disassembly in chunks, using toolbox documentation "
                "and ROM knowledge base as context. Results are reviewed before being applied."
            )
        if hasattr(self, "_actions_header"):
            self._actions_header.setStyleSheet(
                f"color: {theme.success}; font-size: 10px; font-weight: bold;"
            )
        if hasattr(self, "_progress_header"):
            self._progress_header.setStyleSheet(
                f"color: {theme.link}; font-size: 10px; font-weight: bold;"
            )
        if hasattr(self, "_status_label"):
            self._status_label.setStyleSheet(
                f"color: {theme.foreground}; font-size: 11px;"
            )
        if hasattr(self, "_cancel_btn"):
            self._cancel_btn.setStyleSheet(f"""
                QPushButton {{
                    background: {theme.error};
                    border: none;
                    border-radius: 4px;
                    color: white;
                    padding: 4px 12px;
                    font-size: 10px;
                }}
                QPushButton:hover {{ background: {theme.error}; }}
                QPushButton:disabled {{
                    background: {theme.hover_background};
                    color: {theme.muted_foreground};
                }}
            """)
        if hasattr(self, "_percent_label"):
            self._percent_label.setStyleSheet(
                f"color: {theme.muted_foreground}; font-size: 11px; min-width: 40px;"
            )
        if hasattr(self, "_chunk_label"):
            self._chunk_label.setStyleSheet(
                f"color: {theme.muted_foreground}; font-size: 10px;"
            )
        if hasattr(self, "_bank_header"):
            self._bank_header.setStyleSheet(
                f"color: {theme.warning}; font-size: 10px; font-weight: bold;"
            )
        if hasattr(self, "_bank_overall_label"):
            self._bank_overall_label.setStyleSheet(
                f"color: {theme.muted_foreground}; font-size: 10px;"
            )
        if hasattr(self, "_bank_total_label"):
            self._bank_total_label.setStyleSheet(
                f"color: {theme.success}; font-size: 10px; margin-top: 4px;"
            )
        if hasattr(self, "_session_header"):
            self._session_header.setStyleSheet(
                f"color: {theme.chart_4}; font-size: 10px; font-weight: bold;"
            )
        if hasattr(self, "_learning_label"):
            self._learning_label.setStyleSheet(
                f"color: {theme.success}; font-size: 10px;"
            )
        # Re-style all action buttons.
        for btn, role in self._action_buttons:
            btn.setStyleSheet(self._action_button_stylesheet(role))

    def _action_button_stylesheet(self, color_role: str) -> str:
        theme = ThemeManager.instance().colors
        color = getattr(theme, color_role, theme.link)
        return f"""
            QPushButton {{
                background: {theme.hover_background};
                border: 1px solid {theme.border};
                border-radius: 4px;
                color: {color};
                padding: 6px 10px;
                font-size: 10px;
                font-weight: bold;
            }}
            QPushButton:hover {{
                background: {theme.border};
                border-color: {color};
            }}
            QPushButton:pressed {{
                background: {theme.card_background};
            }}
            QPushButton:disabled {{
                background: {theme.card_background};
                color: {theme.muted_foreground};
                border-color: {theme.card_background};
            }}
        """

    def _setup_ui(self):
        from PySide6.QtWidgets import QFrame, QScrollArea, QSizePolicy

        # Scroll area + container.  Styling is applied in _apply_theme.
        self._scroll = QScrollArea()
        self._scroll.setWidgetResizable(True)
        self._scroll.setFrameShape(QFrame.NoFrame)

        container = QWidget()
        self._scroll.setWidget(container)

        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        main_layout.addWidget(self._scroll)

        layout = QVBoxLayout(container)
        layout.setContentsMargins(8, 8, 8, 8)
        layout.setSpacing(8)

        self._main_header = QLabel("AI ANNOTATION")
        layout.addWidget(self._main_header)

        # Description card
        self._desc_frame = QFrame()
        desc_layout = QVBoxLayout(self._desc_frame)
        desc_layout.setContentsMargins(12, 8, 12, 8)

        self._desc_label = QLabel("")  # Populated in _apply_theme
        self._desc_label.setWordWrap(True)
        desc_layout.addWidget(self._desc_label)

        layout.addWidget(self._desc_frame)

        # === QUICK ACTIONS ===
        self._actions_frame = QFrame()
        actions_layout = QVBoxLayout(self._actions_frame)
        actions_layout.setContentsMargins(12, 8, 12, 8)
        actions_layout.setSpacing(6)

        self._actions_header = QLabel("QUICK ACTIONS")
        actions_layout.addWidget(self._actions_header)

        # Primary actions row
        btn_row1 = QHBoxLayout()
        btn_row1.setSpacing(6)

        self._annotate_btn = self._create_action_button(
            "Annotate Selection", "Generate AI comments for selected address range",
            "link",
        )
        self._annotate_btn.clicked.connect(self._on_annotate_selection)
        self._annotate_btn.setEnabled(False)
        btn_row1.addWidget(self._annotate_btn)

        self._component_btn = self._create_action_button(
            "Annotate Component", "Annotate current ROM component",
            "chart_4",
        )
        self._component_btn.clicked.connect(self._on_annotate_component)
        self._component_btn.setEnabled(False)
        btn_row1.addWidget(self._component_btn)

        actions_layout.addLayout(btn_row1)

        # Secondary actions row
        btn_row2 = QHBoxLayout()
        btn_row2.setSpacing(6)

        self._full_rom_btn = self._create_action_button(
            "Annotate Full ROM", "Annotate all banks ($FC-$FF)",
            "warning",
        )
        self._full_rom_btn.clicked.connect(self._on_annotate_full_rom)
        self._full_rom_btn.setEnabled(False)
        btn_row2.addWidget(self._full_rom_btn)

        self._load_btn = self._create_action_button(
            "Load Saved", "Load previously saved AI annotations",
            "success",
        )
        self._load_btn.clicked.connect(self._on_load_annotations)
        self._load_btn.setEnabled(False)
        btn_row2.addWidget(self._load_btn)

        actions_layout.addLayout(btn_row2)

        layout.addWidget(self._actions_frame)

        # === PROGRESS ===
        self._progress_frame = QFrame()
        progress_layout = QVBoxLayout(self._progress_frame)
        progress_layout.setContentsMargins(12, 8, 12, 8)
        progress_layout.setSpacing(6)

        self._progress_header = QLabel("PROGRESS")
        progress_layout.addWidget(self._progress_header)

        # Status row
        status_row = QHBoxLayout()
        self._status_label = QLabel("Ready")
        status_row.addWidget(self._status_label)
        status_row.addStretch()

        self._cancel_btn = QPushButton("Cancel")
        self._cancel_btn.clicked.connect(self._on_cancel)
        self._cancel_btn.setEnabled(False)
        self._cancel_btn.setFixedWidth(60)
        status_row.addWidget(self._cancel_btn)

        progress_layout.addLayout(status_row)

        # Progress bar
        progress_bar_row = QHBoxLayout()
        self._progress_bar = AIProgressBar()
        progress_bar_row.addWidget(self._progress_bar, 1)

        self._percent_label = QLabel("0%")
        self._percent_label.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
        progress_bar_row.addWidget(self._percent_label)

        progress_layout.addLayout(progress_bar_row)

        # Chunk info
        self._chunk_label = QLabel("")
        self._chunk_label.setVisible(False)
        progress_layout.addWidget(self._chunk_label)

        layout.addWidget(self._progress_frame)

        # === BANK PROGRESS ===
        self._bank_progress_frame = QFrame()
        bank_progress_layout = QVBoxLayout(self._bank_progress_frame)
        bank_progress_layout.setContentsMargins(12, 8, 12, 8)
        bank_progress_layout.setSpacing(4)

        bank_header_row = QHBoxLayout()
        self._bank_header = QLabel("BANK PROGRESS")
        bank_header_row.addWidget(self._bank_header)
        bank_header_row.addStretch()

        self._bank_overall_label = QLabel("")
        bank_header_row.addWidget(self._bank_overall_label)

        bank_progress_layout.addLayout(bank_header_row)

        # Create progress rows for each bank
        self._bank_progress_rows: dict[int, BankProgressRow] = {}
        for bank_id in [0xFC, 0xFD, 0xFE, 0xFF]:
            row = BankProgressRow(bank_id)
            self._bank_progress_rows[bank_id] = row
            bank_progress_layout.addWidget(row)

        # Total annotations label
        self._bank_total_label = QLabel("")
        bank_progress_layout.addWidget(self._bank_total_label)

        layout.addWidget(self._bank_progress_frame)
        self._bank_progress_frame.setVisible(False)

        # === SESSION MANAGEMENT ===
        self._session_frame = QFrame()
        session_layout = QVBoxLayout(self._session_frame)
        session_layout.setContentsMargins(12, 8, 12, 8)
        session_layout.setSpacing(6)

        self._session_header = QLabel("SESSION")
        session_layout.addWidget(self._session_header)

        session_row = QHBoxLayout()
        session_row.setSpacing(6)

        self._resume_btn = self._create_action_button(
            "Resume Session...", "Resume interrupted annotation session",
            "chart_4",
        )
        self._resume_btn.clicked.connect(self._on_resume_session)
        self._resume_btn.setEnabled(False)
        session_row.addWidget(self._resume_btn)

        self._config_btn = self._create_action_button(
            "Configure...", "Ollama server, model, and API key",
            "muted_foreground",
        )
        self._config_btn.clicked.connect(self._on_configure)
        session_row.addWidget(self._config_btn)

        session_layout.addLayout(session_row)

        # Learning stats
        self._learning_label = QLabel("")
        session_layout.addWidget(self._learning_label)

        layout.addWidget(self._session_frame)

        layout.addStretch()

    def _create_action_button(self, text: str, tooltip: str, color_role: str) -> QPushButton:
        """Create a styled action button keyed by a theme color role."""
        btn = QPushButton(text)
        btn.setToolTip(tooltip)
        btn.setCursor(Qt.PointingHandCursor)
        self._action_buttons.append((btn, color_role))
        btn.setStyleSheet(self._action_button_stylesheet(color_role))
        return btn

    @Slot()
    def _on_annotate_component(self):
        """Request annotation of the current component."""
        self.annotate_component_requested.emit()

    @Slot()
    def _on_annotate_full_rom(self):
        """Request annotation of the full ROM."""
        self.annotate_full_rom_requested.emit()

    @Slot()
    def _on_load_annotations(self):
        """Request loading saved annotations."""
        self.load_annotations_requested.emit()

    def set_selection(self, start: int, end: int):
        """Set the current selection range."""
        self._selection_start = start
        self._selection_end = end
        has_selection = start < end
        self._annotate_btn.setEnabled(has_selection and self._rom_loaded)
        if has_selection:
            self._annotate_btn.setText(f"${start:06X}-${end:06X}")
        else:
            self._annotate_btn.setText("Annotate Selection")

    def set_rom_loaded(self, loaded: bool):
        """Enable/disable controls based on ROM availability."""
        self._rom_loaded = loaded
        # Enable all ROM-dependent buttons
        self._component_btn.setEnabled(loaded)
        self._full_rom_btn.setEnabled(loaded)
        self._load_btn.setEnabled(loaded)
        # Selection button depends on both ROM and selection
        if loaded and not hasattr(self, '_selection_start'):
            self._annotate_btn.setEnabled(False)
            self._annotate_btn.setText("Annotate Selection")

    def set_engine(self, engine: "AnnotationEngine"):
        """Set the annotation engine."""
        self._engine = engine
        self.update_resume_button()

    def set_feedback_store(self, store: "UserFeedbackStore", rom_checksum: str):
        """Set the user feedback store for learning from reviews."""
        self._feedback_store = store
        self._rom_checksum = rom_checksum
        self._update_learning_stats()

    def _update_learning_stats(self):
        """Update the learning statistics display."""
        if not self._feedback_store or not self._rom_checksum:
            self._learning_label.setText("")
            return

        try:
            all_feedback = self._feedback_store.load_all_feedback(self._rom_checksum)
            if not all_feedback:
                self._learning_label.setText("No feedback recorded yet")
                return

            accepted = sum(1 for f in all_feedback if f.action == "accepted")
            rejected = sum(1 for f in all_feedback if f.action == "rejected")
            edited = sum(1 for f in all_feedback if f.action == "edited")

            self._learning_label.setText(
                f"Learning: {accepted} accepted, {edited} edited, {rejected} rejected"
            )
        except Exception:
            self._learning_label.setText("")

    @Slot()
    def _on_annotate_selection(self):
        """Request annotation of the current selection."""
        # Emit signal for main window to handle (it creates the engine)
        self.annotation_requested.emit()

    def _start_annotation(
        self,
        start: int,
        end: int,
        component_name: str = "",
        resume_session_id: Optional[str] = None,
    ):
        """Launch annotation in background thread."""
        if self._engine is None:
            QMessageBox.warning(
                self, "No Engine", "Annotation engine not configured."
            )
            return

        # Update UI
        status_text = "Resuming..." if resume_session_id else "Annotating..."
        self._status_label.setText(status_text)
        self._progress_bar.set_progress(0, QColor(58, 166, 255))  # Blue
        self._percent_label.setText("0%")
        self._chunk_label.setVisible(True)
        self._annotate_btn.setEnabled(False)
        self._component_btn.setEnabled(False)
        self._full_rom_btn.setEnabled(False)
        self._load_btn.setEnabled(False)
        self._resume_btn.setEnabled(False)
        self._cancel_btn.setEnabled(True)

        # Create worker
        self._worker_thread = QThread()
        self._worker = AnnotationWorker(
            self._engine, start, end, component_name, resume_session_id
        )
        self._worker.moveToThread(self._worker_thread)

        # Connect signals
        self._worker_thread.started.connect(self._worker.run)
        self._worker.progress_updated.connect(self._on_progress)
        self._worker.finished.connect(self._on_finished)
        self._worker.error.connect(self._on_error)
        self._worker.finished.connect(self._worker_thread.quit)
        self._worker.error.connect(self._worker_thread.quit)

        self._worker_thread.start()

    @Slot()
    def _on_resume_session(self):
        """Show dialog to resume an interrupted session."""
        if self._engine is None:
            QMessageBox.warning(
                self, "No Engine", "Annotation engine not configured."
            )
            return

        # Get available checkpoints
        checkpoints = self._engine.list_checkpoints()
        resumable = [cp for cp in checkpoints if cp["status"] in ("in_progress", "paused")]

        if not resumable:
            QMessageBox.information(
                self, "No Sessions", "No interrupted sessions to resume."
            )
            return

        # Show selection dialog
        dialog = ResumeSessionDialog(resumable, self)
        if dialog.exec() == QDialog.DialogCode.Accepted:
            session_id = dialog.get_selected_session_id()
            if session_id:
                # Find checkpoint info
                cp = next((c for c in resumable if c["session_id"] == session_id), None)
                if cp:
                    self._start_annotation(
                        cp["start_address"],
                        cp["end_address"],
                        cp.get("component_name", ""),
                        resume_session_id=session_id,
                    )

    def update_resume_button(self):
        """Check for resumable sessions and update button state."""
        if self._engine is None:
            self._resume_btn.setEnabled(False)
            self._resume_btn.setText("Resume Session...")
            return

        checkpoints = self._engine.list_checkpoints()
        resumable = [cp for cp in checkpoints if cp["status"] in ("in_progress", "paused")]

        if resumable:
            self._resume_btn.setEnabled(True)
            self._resume_btn.setText(f"Resume Session... ({len(resumable)})")
        else:
            self._resume_btn.setEnabled(False)
            self._resume_btn.setText("Resume Session...")

    # === BANK PROGRESS METHODS ===

    def show_bank_progress(self, banks: list[int]):
        """Show bank progress section with given banks in pending state."""
        self._bank_progress_frame.setVisible(True)
        self._bank_total_annotations = 0

        # Reset all rows to pending
        for bank_id, row in self._bank_progress_rows.items():
            if bank_id in banks:
                row.set_status(BankStatus.PENDING)
                row.setVisible(True)
            else:
                row.setVisible(False)

        # Update overall label
        self._bank_overall_label.setText(f"0 of {len(banks)} banks")
        self._bank_total_label.setText("")

    def hide_bank_progress(self):
        """Hide the bank progress section."""
        self._bank_progress_frame.setVisible(False)

    def set_bank_status(self, bank_id: int, status: str, progress: float = 0.0, annotation_count: int = 0):
        """Update a specific bank's annotation status.

        Args:
            bank_id: Bank ID (0xFC, 0xFD, 0xFE, 0xFF)
            status: BankStatus value (pending, in_progress, complete, error, skipped)
            progress: Progress percentage 0.0-1.0 (for in_progress status)
            annotation_count: Number of annotations generated (for complete status)
        """
        if bank_id in self._bank_progress_rows:
            self._bank_progress_rows[bank_id].set_status(status, progress, annotation_count)

            # Update overall counts
            self._update_bank_overall_progress()

    def update_bank_progress(self, bank_id: int, progress: float):
        """Update progress for a bank that's currently being annotated."""
        if bank_id in self._bank_progress_rows:
            self._bank_progress_rows[bank_id].set_status(BankStatus.IN_PROGRESS, progress)

    def _update_bank_overall_progress(self):
        """Update the overall bank progress labels."""
        visible_banks = [b for b, row in self._bank_progress_rows.items() if row.isVisible()]
        completed = 0
        total_annotations = 0

        for bank_id in visible_banks:
            row = self._bank_progress_rows[bank_id]
            if row._status == BankStatus.COMPLETE:
                completed += 1
                total_annotations += row._annotation_count

        self._bank_overall_label.setText(f"{completed} of {len(visible_banks)} banks")

        if total_annotations > 0:
            self._bank_total_label.setText(f"Total: {total_annotations:,} annotations")
        else:
            self._bank_total_label.setText("")

    def mark_bank_complete(self, bank_id: int, annotation_count: int):
        """Mark a bank as complete with the final annotation count."""
        self.set_bank_status(bank_id, BankStatus.COMPLETE, 1.0, annotation_count)

    def mark_bank_error(self, bank_id: int):
        """Mark a bank as having encountered an error."""
        self.set_bank_status(bank_id, BankStatus.ERROR, 0.0, 0)

    @Slot(object)
    def _on_progress(self, progress: "AnnotationProgress"):
        """Update progress display."""
        if progress.total_chunks > 0:
            pct = progress.completed_chunks / progress.total_chunks
            self._progress_bar.set_progress(pct, QColor(58, 166, 255))  # Blue while running
            self._percent_label.setText(f"{int(pct * 100)}%")

        # Include token count if available
        token_str = ""
        if progress.tokens_used > 0:
            if progress.tokens_used >= 1000:
                token_str = f" | {progress.tokens_used / 1000:.1f}K tokens"
            else:
                token_str = f" | {progress.tokens_used} tokens"

        self._chunk_label.setText(
            f"Chunk {progress.completed_chunks}/{progress.total_chunks} | "
            f"{progress.annotated_instructions} annotations{token_str}"
        )
        self._chunk_label.setVisible(True)
        self._status_label.setText(progress.status)

    @Slot(list)
    def _on_finished(self, results: list["AnnotationResult"]):
        """Handle completion -- show review dialog."""
        self._chunk_label.setVisible(False)
        self._annotate_btn.setEnabled(True)
        self._component_btn.setEnabled(self._rom_loaded)
        self._full_rom_btn.setEnabled(self._rom_loaded)
        self._load_btn.setEnabled(self._rom_loaded)
        self._cancel_btn.setEnabled(False)
        self.update_resume_button()

        # Update progress to green for success
        self._progress_bar.set_progress(1.0, QColor(63, 185, 80))  # Green
        self._percent_label.setText("100%")

        total = sum(len(r.annotations) for r in results)
        total_tokens = sum(r.tokens_used for r in results)

        # Format completion message with token count
        if total_tokens > 0:
            if total_tokens >= 1000:
                token_str = f" ({total_tokens / 1000:.1f}K tokens)"
            else:
                token_str = f" ({total_tokens} tokens)"
            self._status_label.setText(f"Complete: {total} annotations{token_str}")
        else:
            self._status_label.setText(f"Complete: {total} annotations generated")

        # Store pending annotations for feedback tracking
        self._pending_annotations.clear()
        for result in results:
            for addr, comment in result.annotations.items():
                self._pending_annotations[addr] = comment

        if total > 0:
            dialog = AnnotationReviewDialog(
                results, self,
                feedback_store=self._feedback_store,
                rom_checksum=self._rom_checksum,
            )
            dialog.annotation_accepted.connect(self._on_annotation_accepted)
            dialog.annotation_rejected.connect(self._on_annotation_rejected)
            dialog.annotation_edited.connect(self._on_annotation_edited)
            dialog.section_header_accepted.connect(self._on_section_header_accepted)
            dialog.all_annotations_accepted.connect(self._on_all_annotations_accepted)
            dialog.all_section_headers_accepted.connect(self._on_all_section_headers_accepted)
            dialog.all_file_headers_accepted.connect(self._on_all_file_headers_accepted)
            result = dialog.exec()

            # Emit review_completed signal (True if accepted, False if rejected/closed)
            was_accepted = result == QDialog.DialogCode.Accepted
            self.review_completed.emit(was_accepted)
        else:
            # No annotations generated - still emit signal to continue full ROM flow
            self.review_completed.emit(True)

    @Slot(str)
    def _on_error(self, error_msg: str):
        """Handle error."""
        self._progress_bar.set_progress(0, QColor(248, 81, 73))  # Red for error
        self._chunk_label.setVisible(False)
        self._annotate_btn.setEnabled(True)
        self._component_btn.setEnabled(self._rom_loaded)
        self._full_rom_btn.setEnabled(self._rom_loaded)
        self._load_btn.setEnabled(self._rom_loaded)
        self._cancel_btn.setEnabled(False)
        self.update_resume_button()
        self._status_label.setText(f"Error: {error_msg[:50]}")

        QMessageBox.critical(self, "Annotation Error", error_msg)

        # Emit review_completed to allow full ROM flow to continue/abort
        self.review_completed.emit(False)

    @Slot()
    def _on_cancel(self):
        """Cancel running annotation."""
        if self._engine:
            self._engine.cancel()
        self._status_label.setText("Cancelling...")
        self._cancel_btn.setEnabled(False)

    @Slot()
    def _on_configure(self):
        """Show Ollama configuration dialog."""
        dialog = OllamaConfigDialog(self)
        dialog.set_config(self._config)

        if dialog.exec() == QDialog.DialogCode.Accepted:
            self._config = dialog.get_config()
            # Persist config (except API key) for next session
            OllamaConfigDialog.save_config_to_disk(self._config)

    @Slot(int, str)
    def _on_annotation_accepted(self, addr: int, comment: str):
        """Handle accepted annotation -- apply and store feedback."""
        self.annotations_applied.emit({addr: comment})

        # Store feedback for learning
        if self._feedback_store and self._rom_checksum:
            from ...core.ai_context_enhancer import UserFeedback
            feedback = UserFeedback(
                address=addr,
                original_annotation=comment,
                action="accepted",
            )
            self._feedback_store.store_feedback(self._rom_checksum, feedback)
            self._update_learning_stats()

    @Slot(int)
    def _on_annotation_rejected(self, addr: int):
        """Handle rejected annotation -- store feedback for learning."""
        original = self._pending_annotations.get(addr, "")
        if self._feedback_store and self._rom_checksum and original:
            from ...core.ai_context_enhancer import UserFeedback
            feedback = UserFeedback(
                address=addr,
                original_annotation=original,
                action="rejected",
            )
            self._feedback_store.store_feedback(self._rom_checksum, feedback)
            self._update_learning_stats()

    @Slot(int, str)
    def _on_annotation_edited(self, addr: int, new_comment: str):
        """Handle edited annotation -- apply and store as learning example."""
        self.annotations_applied.emit({addr: new_comment})

        original = self._pending_annotations.get(addr, "")
        if self._feedback_store and self._rom_checksum:
            from ...core.ai_context_enhancer import UserFeedback
            feedback = UserFeedback(
                address=addr,
                original_annotation=original,
                action="edited",
                edited_text=new_comment,
            )
            self._feedback_store.store_feedback(self._rom_checksum, feedback)
            self._update_learning_stats()

    @Slot(dict)
    def _on_all_annotations_accepted(self, annotations: dict):
        """Handle bulk accept of all annotations."""
        if annotations:
            self.annotations_applied.emit(annotations)
            self._update_learning_stats()

    @Slot(int, str)
    def _on_section_header_accepted(self, addr: int, header: str):
        """Handle accepted section header."""
        self.section_header_applied.emit(addr, header)

    @Slot(dict)
    def _on_all_section_headers_accepted(self, headers: dict):
        """Handle bulk accept of all section headers."""
        if headers:
            self.section_headers_applied.emit(headers)

    @Slot(list)
    def _on_all_file_headers_accepted(self, headers: list):
        """Handle bulk accept of all file headers."""
        if headers:
            self.file_headers_applied.emit(headers)

    def get_config(self) -> dict:
        """Get current Ollama configuration."""
        return self._config.copy()
