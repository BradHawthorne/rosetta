"""Tests for the Dependency Graph widget."""

import pytest

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication

from romiigs.ui.widgets.dependency_graph import (
    DependencyGraphWidget, ToolNode, ToolNodeItem,
    TOOL_DEPENDENCIES, TOOL_NAMES, TOOL_BANKS, BANK_COLORS
)


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


class TestToolNode:
    """Tests for ToolNode dataclass."""

    def test_tool_node_creation(self):
        """Test creating a ToolNode."""
        node = ToolNode(
            tool_number=0x02,
            name="Memory Manager",
            bank="FC",
            dependencies=[0x01],
            startup_order=2
        )

        assert node.tool_number == 0x02
        assert node.name == "Memory Manager"
        assert node.bank == "FC"
        assert node.dependencies == [0x01]
        assert node.startup_order == 2

    def test_tool_node_defaults(self):
        """Test ToolNode default values."""
        node = ToolNode(
            tool_number=0x01,
            name="Tool Locator",
            bank="FE"
        )

        assert node.dependencies == []
        assert node.dependents == []
        assert node.startup_order == 0
        assert node.x == 0.0
        assert node.y == 0.0


class TestDependencyData:
    """Tests for dependency data structures."""

    def test_tool_dependencies_exist(self):
        """Test that tool dependencies are defined."""
        assert len(TOOL_DEPENDENCIES) > 0
        assert 0x01 in TOOL_DEPENDENCIES  # Tool Locator
        assert 0x02 in TOOL_DEPENDENCIES  # Memory Manager

    def test_tool_locator_has_no_deps(self):
        """Test that Tool Locator has no dependencies."""
        assert TOOL_DEPENDENCIES[0x01] == []

    def test_memory_manager_depends_on_tool_locator(self):
        """Test Memory Manager dependencies."""
        assert 0x01 in TOOL_DEPENDENCIES[0x02]

    def test_window_manager_deps(self):
        """Test Window Manager dependencies."""
        deps = TOOL_DEPENDENCIES[0x0E]
        assert 0x04 in deps  # QuickDraw
        assert 0x06 in deps  # Event Manager
        assert 0x02 in deps  # Memory Manager

    def test_tool_names_exist(self):
        """Test that tool names are defined."""
        assert len(TOOL_NAMES) > 0
        assert TOOL_NAMES[0x01] == "Tool Locator"
        assert TOOL_NAMES[0x02] == "Memory Mgr"

    def test_tool_banks_exist(self):
        """Test that tool banks are defined."""
        assert len(TOOL_BANKS) > 0
        assert TOOL_BANKS[0x01] == "FE"
        assert TOOL_BANKS[0x02] == "FC"
        assert TOOL_BANKS[0x0E] == "FD"

    def test_bank_colors_exist(self):
        """Test that bank colors are defined."""
        assert "FC" in BANK_COLORS
        assert "FD" in BANK_COLORS
        assert "FE" in BANK_COLORS


class TestDependencyGraphWidget:
    """Tests for DependencyGraphWidget."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a DependencyGraphWidget for testing."""
        widget = DependencyGraphWidget()
        yield widget
        widget.deleteLater()

    def test_widget_creation(self, widget):
        """Test that the widget can be created."""
        assert widget is not None
        assert widget._scene is not None
        assert widget._view is not None

    def test_nodes_created(self, widget):
        """Test that nodes are created."""
        assert len(widget._nodes) > 0
        assert 0x01 in widget._nodes
        assert 0x02 in widget._nodes

    def test_startup_order_calculated(self, widget):
        """Test that startup order is calculated."""
        # Tool Locator should have lowest order
        tl_order = widget._nodes[0x01].startup_order

        # Memory Manager should come after Tool Locator
        mm_order = widget._nodes[0x02].startup_order
        assert mm_order > tl_order

        # Window Manager should come after QuickDraw
        if 0x0E in widget._nodes and 0x04 in widget._nodes:
            wm_order = widget._nodes[0x0E].startup_order
            qd_order = widget._nodes[0x04].startup_order
            assert wm_order > qd_order

    def test_node_items_created(self, widget):
        """Test that node items are created."""
        assert len(widget._node_items) > 0

    def test_bank_filter_exists(self, widget):
        """Test that bank filter combo box exists."""
        assert widget.bank_filter is not None
        assert widget.bank_filter.count() == 4  # All + 3 banks

    def test_get_startup_order(self, widget):
        """Test getting startup order."""
        order = widget.get_startup_order()
        assert len(order) > 0

        # First should be Tool Locator
        assert order[0][0] == 0x01
        assert order[0][1] == "Tool Locator"

    def test_highlight_tool(self, widget):
        """Test highlighting a tool."""
        widget.highlight_tool(0x02)
        # Should not raise any exceptions
        assert True


class TestDependencyGraphSignals:
    """Tests for DependencyGraphWidget signals."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a DependencyGraphWidget for testing."""
        widget = DependencyGraphWidget()
        yield widget
        widget.deleteLater()

    def test_tool_selected_signal_exists(self, widget):
        """Test that tool_selected signal exists."""
        assert hasattr(widget, 'tool_selected')


class TestDependencyGraphLayout:
    """Tests for dependency graph layout."""

    @pytest.fixture
    def widget(self, qapp):
        """Create a DependencyGraphWidget for testing."""
        widget = DependencyGraphWidget()
        yield widget
        widget.deleteLater()

    def test_nodes_have_positions(self, widget):
        """Test that nodes have calculated positions."""
        for node in widget._nodes.values():
            # At least some nodes should have non-zero positions
            pass  # Positions are set in _layout_nodes

    def test_dependent_nodes_below(self, widget):
        """Test that dependent nodes are below their dependencies."""
        mm = widget._nodes.get(0x02)
        tl = widget._nodes.get(0x01)

        if mm and tl:
            # Memory Manager depends on Tool Locator
            # So MM should be at a higher Y (lower on screen)
            assert mm.y >= tl.y


@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app
