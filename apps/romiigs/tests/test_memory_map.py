"""Tests for the Memory Map widget."""

import pytest

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import QRectF

from romiigs.ui.memory_map.map_widget import (
    MemoryMapWidget, ComponentRectItem, ToolboxComponentRectItem
)
from romiigs.core.component import Component, ComponentId
from romiigs.core.rom_definitions import ComponentDef


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestMemoryMapWidget:
    """Tests for MemoryMapWidget."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a MemoryMapWidget for testing."""
        widget = MemoryMapWidget()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test that the widget can be created."""
        assert widget is not None
        assert widget._scene is not None

    def test_initial_state(self, widget):
        """Test initial state without ROM loaded."""
        assert widget._rom is None
        assert len(widget._component_items) == 0
        assert len(widget._toolbox_items) == 0

    def test_zoom_level_initial(self, widget):
        """Test initial zoom level."""
        assert widget._zoom_level == 1.0

    def test_bank_definitions_loaded(self, widget):
        """Test that bank definitions can be loaded."""
        # The widget should have a loader
        assert widget._def_loader is not None

    def test_layout_constants(self, widget):
        """Test layout constants are defined.

        BANK_HEIGHT / BANK_WIDTH are now computed dynamically from the
        viewport; only MIN_BANK_HEIGHT is a static class constant.
        """
        assert widget.MIN_BANK_HEIGHT > 0
        assert widget.BANK_MARGIN >= 0
        assert widget.LABEL_WIDTH > 0


class TestComponentRectItem:
    """Tests for ComponentRectItem."""

    @pytest.fixture
    def qapp_fixture(self, qapp):
        """Ensure Qt app exists."""
        return qapp

    def test_component_rect_creation(self, qapp_fixture):
        """Test creating a ComponentRectItem."""
        comp = Component(
            id=ComponentId.SERIAL,
            name="Serial",
            offset=0x0000,
            size=0x3400,
            color="#4CAF50",
            description="Serial Driver"
        )
        rect = QRectF(0, 0, 100, 50)
        item = ComponentRectItem(comp, rect)

        assert item.component == comp
        assert item.rect() == rect

    def test_component_rect_color(self, qapp_fixture):
        """Test that component rect has correct color."""
        comp = Component(
            id=ComponentId.SERIAL,
            name="Serial",
            offset=0x0000,
            size=0x3400,
            color="#4CAF50",
            description="Serial Driver"
        )
        rect = QRectF(0, 0, 100, 50)
        item = ComponentRectItem(comp, rect)

        # Check brush color
        brush_color = item.brush().color()
        assert brush_color.name() == "#4caf50"


class TestToolboxComponentRectItem:
    """Tests for ToolboxComponentRectItem."""

    @pytest.fixture
    def qapp_fixture(self, qapp):
        """Ensure Qt app exists."""
        return qapp

    def test_toolbox_rect_creation(self, qapp_fixture):
        """Test creating a ToolboxComponentRectItem."""
        comp = ComponentDef(
            id="MEMORY_MANAGER",
            name="Memory Manager",
            address=0xFC0000,
            size=8192,
            color="#E91E63",
            tool_number=0x02,
            description="Heap management"
        )
        rect = QRectF(0, 0, 100, 50)
        item = ToolboxComponentRectItem(comp, "FC", rect)

        assert item.component == comp
        assert item.bank_id == "FC"
        assert item.rect() == rect

    def test_toolbox_rect_color(self, qapp_fixture):
        """Test that toolbox component rect has correct color."""
        comp = ComponentDef(
            id="MEMORY_MANAGER",
            name="Memory Manager",
            address=0xFC0000,
            size=8192,
            color="#E91E63",
            tool_number=0x02,
            description="Heap management"
        )
        rect = QRectF(0, 0, 100, 50)
        item = ToolboxComponentRectItem(comp, "FC", rect)

        # Check brush color
        brush_color = item.brush().color()
        assert brush_color.name() == "#e91e63"

    def test_toolbox_rect_with_functions(self, qapp_fixture):
        """Test toolbox component with functions."""
        from romiigs.core.rom_definitions import FunctionDef

        comp = ComponentDef(
            id="MEMORY_MANAGER",
            name="Memory Manager",
            address=0xFC0000,
            size=8192,
            color="#E91E63",
            tool_number=0x02,
            functions=[
                FunctionDef(0x0902, "NewHandle", "Allocate block"),
                FunctionDef(0x0A02, "DisposeHandle", "Free block"),
            ]
        )
        rect = QRectF(0, 0, 100, 50)
        item = ToolboxComponentRectItem(comp, "FC", rect)

        assert len(item.component.functions) == 2
        assert item.component.tool_number == 0x02


class TestMemoryMapSignals:
    """Tests for MemoryMapWidget signals."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a MemoryMapWidget for testing."""
        widget = MemoryMapWidget()
        yield widget
        widget.deleteLater()

    def test_address_clicked_signal_exists(self, widget):
        """Test that address_clicked signal exists."""
        assert hasattr(widget, 'address_clicked')

    def test_component_selected_signal_exists(self, widget):
        """Test that component_selected signal exists."""
        assert hasattr(widget, 'component_selected')


class TestMultiBankSupport:
    """Tests for multi-bank memory map support."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a MemoryMapWidget for testing."""
        widget = MemoryMapWidget()
        yield widget
        widget.deleteLater()

    def test_bank_definitions_dict_exists(self, widget):
        """Test that bank definitions dict exists."""
        assert hasattr(widget, '_bank_definitions')
        assert isinstance(widget._bank_definitions, dict)

    def test_toolbox_items_list_exists(self, widget):
        """Test that toolbox items list exists."""
        assert hasattr(widget, '_toolbox_items')
        assert isinstance(widget._toolbox_items, list)

    def test_def_loader_exists(self, widget):
        """Test that definition loader exists."""
        assert hasattr(widget, '_def_loader')
        assert widget._def_loader is not None


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app
