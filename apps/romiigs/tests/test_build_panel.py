"""Tests for build panel (build_panel.py)."""

import pytest

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import Qt
from PySide6.QtGui import QColor

from romiigs.ui.toolchain.build_panel import (
    BuildMessagesWidget, BuildLogWidget, BuildPanel
)
from romiigs.toolchain import BuildMessage, BuildResult, BuildStatus


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestBuildMessagesWidget:
    """Tests for BuildMessagesWidget."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a BuildMessagesWidget for testing."""
        widget = BuildMessagesWidget()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test widget creates successfully."""
        assert widget is not None

    def test_header_labels(self, widget):
        """Test widget has correct headers."""
        headers = [widget.headerItem().text(i) for i in range(3)]
        assert "Type" in headers
        assert "Location" in headers
        assert "Message" in headers

    def test_set_empty_messages(self, widget):
        """Test setting empty messages list."""
        widget.set_messages([])
        assert widget.topLevelItemCount() == 0

    def test_set_error_message(self, widget):
        """Test setting error message."""
        msg = BuildMessage(
            level="error",
            message="Undefined symbol 'FOO'",
            file="test.asm",
            line=42,
            column=5,
            raw_line="test.asm:42:5: error: Undefined symbol 'FOO'",
        )
        widget.set_messages([msg])

        assert widget.topLevelItemCount() == 1
        item = widget.topLevelItem(0)
        assert item.text(0) == "ERROR"
        assert "Undefined" in item.text(2)

    def test_set_warning_message(self, widget):
        """Test setting warning message."""
        msg = BuildMessage(
            level="warning",
            message="Label not used",
            file="test.asm",
            line=10,
            column=1,
            raw_line="test.asm:10:1: warning: Label not used",
        )
        widget.set_messages([msg])

        assert widget.topLevelItemCount() == 1
        item = widget.topLevelItem(0)
        assert item.text(0) == "WARNING"

    def test_multiple_messages(self, widget):
        """Test setting multiple messages."""
        messages = [
            BuildMessage(level="error", message="Error 1", file="a.asm", line=1, column=0, raw_line=""),
            BuildMessage(level="warning", message="Warning 1", file="b.asm", line=2, column=0, raw_line=""),
            BuildMessage(level="note", message="Note 1", file="c.asm", line=3, column=0, raw_line=""),
        ]
        widget.set_messages(messages)

        assert widget.topLevelItemCount() == 3

    def test_message_stored_in_user_role(self, widget):
        """Test message is stored in user role for navigation."""
        msg = BuildMessage(
            level="error",
            message="Test error",
            file="test.asm",
            line=42,
            column=5,
            raw_line="test.asm:42:5: error: Test error",
        )
        widget.set_messages([msg])

        item = widget.topLevelItem(0)
        stored_msg = item.data(0, Qt.UserRole)
        assert stored_msg.file == "test.asm"
        assert stored_msg.line == 42

    def test_message_selected_signal(self, widget, qapp):
        """Test message_selected signal is emitted on double-click."""
        msg = BuildMessage(
            level="error",
            message="Test error",
            file="test.asm",
            line=42,
            column=5,
            raw_line="test.asm:42:5: error: Test error",
        )
        widget.set_messages([msg])

        signals = []
        widget.message_selected.connect(lambda f, l, c: signals.append((f, l, c)))

        # Simulate item click
        item = widget.topLevelItem(0)
        widget._on_item_clicked(item, 0)
        qapp.processEvents()

        assert len(signals) == 1
        assert signals[0] == ("test.asm", 42, 5)


class TestBuildLogWidget:
    """Tests for BuildLogWidget."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a BuildLogWidget for testing."""
        widget = BuildLogWidget()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test widget creates successfully."""
        assert widget is not None
        assert widget.isReadOnly()

    def test_append_text(self, widget):
        """Test appending text."""
        widget.append_text("Hello, World!")
        assert "Hello, World!" in widget.toPlainText()

    def test_append_text_with_color(self, widget):
        """Test appending text with color."""
        widget.append_text("Red text", QColor("#FF0000"))
        assert "Red text" in widget.toPlainText()

    def test_append_result_success(self, widget):
        """Test appending successful build result."""
        from pathlib import Path
        result = BuildResult(
            status=BuildStatus.SUCCESS,
            command="asmiigs test.asm",
            return_code=0,
            stdout="Assembled successfully",
            stderr="",
            messages=[],
            output_file=Path("test.obj"),
        )
        widget.append_result(result)

        text = widget.toPlainText()
        assert "asmiigs" in text
        assert "Assembled successfully" in text
        assert "succeeded" in text.lower()

    def test_append_result_error(self, widget):
        """Test appending failed build result."""
        result = BuildResult(
            status=BuildStatus.ERROR,
            command="asmiigs test.asm",
            return_code=1,
            stdout="",
            stderr="Error: Undefined symbol",
            messages=[
                BuildMessage(
                    level="error",
                    message="Undefined symbol",
                    file="test.asm",
                    line=1,
                    column=0,
                    raw_line="",
                )
            ],
            output_file=None,
        )
        widget.append_result(result)

        text = widget.toPlainText()
        assert "failed" in text.lower()

    def test_append_result_warning(self, widget):
        """Test appending build result with warnings."""
        from pathlib import Path
        result = BuildResult(
            status=BuildStatus.WARNING,
            command="asmiigs test.asm",
            return_code=0,
            stdout="",
            stderr="Warning: Label not used",
            messages=[
                BuildMessage(
                    level="warning",
                    message="Label not used",
                    file="test.asm",
                    line=1,
                    column=0,
                    raw_line="",
                )
            ],
            output_file=Path("test.obj"),
        )
        widget.append_result(result)

        text = widget.toPlainText()
        assert "warning" in text.lower()


class TestBuildPanel:
    """Tests for BuildPanel widget."""

    @pytest.fixture
    def panel(self, qapp):
        """Create a BuildPanel for testing."""
        panel = BuildPanel()
        yield panel
        panel.deleteLater()

    def test_panel_creation(self, panel):
        """Test panel creates successfully."""
        assert panel is not None

    def test_initial_state(self, panel):
        """Test panel initial state."""
        assert panel.config is None
        assert panel.worker is None

    def test_ui_components_exist(self, panel):
        """Test UI components exist."""
        assert panel.target_combo is not None
        assert panel.btn_build is not None
        assert panel.btn_stop is not None
        assert panel.progress_bar is not None
        assert panel.status_label is not None
        assert panel.messages_widget is not None
        assert panel.log_widget is not None

    def test_build_button_state(self, panel):
        """Test build button is enabled initially."""
        assert panel.btn_build.isEnabled()

    def test_stop_button_disabled_initially(self, panel):
        """Test stop button is disabled initially."""
        assert not panel.btn_stop.isEnabled()

    def test_status_label_initial_text(self, panel):
        """Test status label shows Ready."""
        assert panel.status_label.text() == "Ready"

    def test_navigate_to_file_signal_exists(self, panel):
        """Test navigate_to_file signal exists."""
        # Should be able to connect to it
        connected = []
        panel.navigate_to_file.connect(lambda f, l, c: connected.append((f, l, c)))
        assert len(connected) == 0  # No signal emitted yet

    def test_on_clear(self, panel):
        """Test clearing output."""
        # Add some content
        panel.log_widget.append_text("Test content")
        assert panel.log_widget.toPlainText() != ""

        # Clear
        panel._on_clear()
        assert panel.log_widget.toPlainText() == ""

    def test_on_message_selected(self, panel, qapp):
        """Test message selection triggers navigation signal."""
        signals = []
        panel.navigate_to_file.connect(lambda f, l, c: signals.append((f, l, c)))

        panel._on_message_selected("test.asm", 42, 5)
        qapp.processEvents()

        assert len(signals) == 1
        assert signals[0] == ("test.asm", 42, 5)

    def test_reset_ui(self, panel):
        """Test reset UI restores default state."""
        # Simulate in-progress state
        panel.btn_build.setEnabled(False)
        panel.btn_stop.setEnabled(True)

        # Reset
        panel._reset_ui()

        assert panel.btn_build.isEnabled()
        assert not panel.btn_stop.isEnabled()
