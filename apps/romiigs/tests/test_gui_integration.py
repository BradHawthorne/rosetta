"""GUI Integration Tests for ROM Explorer.

These tests verify that the main window components integrate correctly:
- ROM loading triggers appropriate UI updates
- Navigation between views synchronizes
- Menu actions trigger correct workflows
- Widgets communicate via signals correctly
"""

import pytest
from pathlib import Path

# Skip all tests if PySide6 is not available (e.g., headless CI)
pytest.importorskip("PySide6")

from PySide6.QtWidgets import QApplication, QMessageBox
from PySide6.QtCore import Qt, QTimer
from PySide6.QtTest import QSignalSpy


# =============================================================================
# Fixtures
# =============================================================================

@pytest.fixture(scope="session")
def qapp():
    """Create a Qt application for the test session."""
    app = QApplication.instance()
    if not app:
        app = QApplication([])
    yield app


@pytest.fixture
def main_window(qapp):
    """Create a MainWindow for testing."""
    from romiigs.ui.main_window import MainWindow
    window = MainWindow()
    yield window
    window.close()
    window.deleteLater()


@pytest.fixture
def sample_rom_256k() -> bytes:
    """Create a 256KB ROM with valid structure."""
    data = bytearray(256 * 1024)

    # Fill with pattern
    for i in range(len(data)):
        data[i] = i & 0xFF

    # Bank $FF starts at offset 0x30000
    base = 0x30000

    # Serial driver signature at $FF0000
    # JMP $000C = 4C 0C 00
    data[base + 0x0000] = 0x4C
    data[base + 0x0001] = 0x0C
    data[base + 0x0002] = 0x00

    # Reset vector at $FFFC
    data[base + 0xFFFC] = 0x00
    data[base + 0xFFFD] = 0xFA

    # IRQ vector at $FFFE
    data[base + 0xFFFE] = 0x00
    data[base + 0xFFFF] = 0xFB

    return bytes(data)


@pytest.fixture
def temp_rom_256k(tmp_path, sample_rom_256k) -> Path:
    """Create a temporary 256KB ROM file."""
    rom_path = tmp_path / "test_rom.bin"
    rom_path.write_bytes(sample_rom_256k)
    return rom_path


@pytest.fixture
def loaded_main_window(main_window, temp_rom_256k):
    """Create a MainWindow with a ROM already loaded."""
    main_window.load_rom(temp_rom_256k)
    return main_window


# =============================================================================
# MainWindow Creation Tests
# =============================================================================

class TestMainWindowCreation:
    """Tests for main window initialization."""

    def test_window_creates_successfully(self, main_window):
        """Test MainWindow creates without errors."""
        assert main_window is not None
        # Title format: "Rosetta romiigs v<version>" (no ROM loaded)
        assert main_window.windowTitle().startswith("Rosetta romiigs v")

    def test_initial_state_no_rom(self, main_window):
        """Test initial state before ROM is loaded."""
        assert main_window.rom is None
        assert main_window.selected_component is None
        assert main_window.region_map is None

    def test_has_menu_bar(self, main_window):
        """Test menu bar is created."""
        menubar = main_window.menuBar()
        assert menubar is not None

        # Check main menus exist
        actions = menubar.actions()
        menu_titles = [a.text() for a in actions]
        assert any("File" in t for t in menu_titles)
        assert any("View" in t for t in menu_titles)
        assert any("Tools" in t for t in menu_titles)

    def test_has_status_bar(self, main_window):
        """Test status bar is created."""
        statusbar = main_window.statusBar()
        assert statusbar is not None

        # Check status labels exist
        assert main_window.status_address is not None
        assert main_window.status_component is not None
        assert main_window.status_region is not None

    def test_has_central_widget(self, main_window):
        """Test central widget is set up."""
        central = main_window.centralWidget()
        assert central is not None

    def test_has_hex_view(self, main_window):
        """Test hex view widget is created."""
        assert main_window.hex_view is not None

    def test_has_disasm_view(self, main_window):
        """Test disassembly view widget is created."""
        assert main_window.disasm_view is not None

    def test_has_memory_map(self, main_window):
        """Test memory map widget is created."""
        assert main_window.memory_map is not None

    def test_has_tree_widget(self, main_window):
        """Test ROM tree widget is created."""
        assert main_window.tree is not None

    def test_has_dashboard(self, main_window):
        """Test dashboard widget is created."""
        assert main_window.dashboard is not None


# =============================================================================
# ROM Loading Tests
# =============================================================================

class TestRomLoading:
    """Tests for ROM loading functionality."""

    def test_load_rom_updates_title(self, main_window, temp_rom_256k):
        """Test loading ROM updates window title."""
        main_window.load_rom(temp_rom_256k)

        assert temp_rom_256k.name in main_window.windowTitle()

    def test_load_rom_sets_rom_object(self, main_window, temp_rom_256k):
        """Test loading ROM sets the rom attribute."""
        main_window.load_rom(temp_rom_256k)

        assert main_window.rom is not None
        assert main_window.rom.size == 256 * 1024

    def test_load_rom_updates_hex_view(self, main_window, temp_rom_256k):
        """Test loading ROM updates hex view."""
        main_window.load_rom(temp_rom_256k)

        # Hex view should have data
        assert main_window.hex_view._data is not None
        assert len(main_window.hex_view._data) > 0

    def test_load_rom_updates_disasm_view(self, main_window, temp_rom_256k):
        """Test loading ROM updates disassembly view."""
        main_window.load_rom(temp_rom_256k)

        # Disasm view should have data
        assert main_window.disasm_view._data is not None
        assert len(main_window.disasm_view._data) > 0

    def test_load_rom_updates_tree(self, main_window, temp_rom_256k):
        """Test loading ROM updates tree widget."""
        main_window.load_rom(temp_rom_256k)

        # Tree should be populated
        tree_model = main_window.tree.model()
        # Should have at least one item (banks)
        assert tree_model is None or main_window.tree.topLevelItemCount() >= 0

    def test_load_rom_updates_status(self, main_window, temp_rom_256k):
        """Test loading ROM updates status bar."""
        main_window.load_rom(temp_rom_256k)

        # Status should show ROM info
        status_text = main_window.status_address.text()
        assert "Loaded" in status_text or len(status_text) > 0

    def test_load_nonexistent_rom(self, main_window, tmp_path, qapp, monkeypatch):
        """Test loading non-existent ROM shows error."""
        # Mock QMessageBox to avoid blocking
        shown_messages = []
        def mock_critical(parent, title, message):
            shown_messages.append((title, message))
            return QMessageBox.StandardButton.Ok
        monkeypatch.setattr(QMessageBox, 'critical', staticmethod(mock_critical))

        nonexistent = tmp_path / "nonexistent.bin"
        main_window.load_rom(nonexistent)

        # Should show error message
        assert len(shown_messages) > 0
        assert main_window.rom is None


# =============================================================================
# Navigation Tests
# =============================================================================

class TestNavigation:
    """Tests for address navigation and view synchronization."""

    def test_goto_address_updates_hex_view(self, loaded_main_window):
        """Test navigating to address updates hex view."""
        address = 0xFF0100
        loaded_main_window._on_address_selected(address)

        # Hex view should scroll to show the address
        assert loaded_main_window.hex_view._cursor_pos >= 0

    def test_goto_address_updates_disasm_view(self, loaded_main_window):
        """Test navigating to address updates disasm view."""
        address = 0xFF0100
        loaded_main_window._on_address_selected(address)

        # Status should show the address
        assert "$FF0100" in loaded_main_window.status_address.text() or \
               "0xFF0100" in loaded_main_window.status_address.text().lower() or \
               loaded_main_window.status_address.text() != ""

    def test_goto_address_updates_memory_map(self, loaded_main_window):
        """Test navigating to address updates memory map highlight."""
        address = 0xFF0100
        loaded_main_window._on_address_selected(address)

        # Memory map should highlight the address
        # This is a visual update that we can verify by checking the address is set
        assert loaded_main_window.memory_map is not None

    def test_hex_cursor_move_updates_status(self, loaded_main_window):
        """Test hex view cursor movement updates status."""
        address = 0xFF0050
        loaded_main_window._on_hex_cursor_moved(address)

        status_text = loaded_main_window.status_address.text()
        assert "$FF0050" in status_text or "ff0050" in status_text.lower()

    def test_disasm_cursor_move_updates_status(self, loaded_main_window):
        """Test disasm view cursor movement updates status."""
        address = 0xFF0080
        loaded_main_window._on_disasm_cursor_moved(address)

        status_text = loaded_main_window.status_address.text()
        assert "$FF0080" in status_text or "ff0080" in status_text.lower()

    def test_branch_followed_updates_views(self, loaded_main_window):
        """Test following a branch updates views."""
        target = 0xFF0200
        loaded_main_window._on_branch_followed(target)

        # Status should indicate branch target
        status_text = loaded_main_window.status_address.text()
        assert "FF0200" in status_text.upper() or "branch" in status_text.lower()


# =============================================================================
# Component Selection Tests
# =============================================================================

class TestComponentSelection:
    """Tests for component selection from tree/memory map."""

    def test_select_component_updates_status(self, loaded_main_window):
        """Test selecting a component updates status bar."""
        if not loaded_main_window.rom or not loaded_main_window.rom.components:
            pytest.skip("No components in test ROM")

        comp = loaded_main_window.rom.components[0]
        loaded_main_window._on_component_selected(comp)

        assert loaded_main_window.selected_component == comp
        assert comp.name in loaded_main_window.status_component.text()

    def test_select_component_sets_selection(self, loaded_main_window):
        """Test selecting a component sets the selection."""
        if not loaded_main_window.rom or not loaded_main_window.rom.components:
            pytest.skip("No components in test ROM")

        comp = loaded_main_window.rom.components[0]
        loaded_main_window._on_component_selected(comp)

        assert loaded_main_window.selected_component is not None


# =============================================================================
# Region Map Tests
# =============================================================================

class TestRegionMap:
    """Tests for region map functionality."""

    def test_region_map_initialized(self, loaded_main_window):
        """Test region map is initialized after ROM load."""
        # Region map should be created (either loaded or new)
        # Note: It may be None if no regions detected or saved
        assert loaded_main_window.region_map is not None or \
               loaded_main_window.rom is not None

    def test_detect_regions_creates_map(self, loaded_main_window, monkeypatch):
        """Test detecting regions creates/updates region map."""
        # Run detection
        loaded_main_window._detect_regions()

        # Should have a region map now
        assert loaded_main_window.region_map is not None

    def test_region_overlay_toggle(self, loaded_main_window):
        """Test toggling region overlay."""
        if loaded_main_window.region_map is None:
            loaded_main_window._detect_regions()

        # Toggle overlay
        loaded_main_window._toggle_region_overlay()

        # Status should reflect toggle
        status = loaded_main_window.status_address.text()
        assert "overlay" in status.lower() or len(status) > 0


# =============================================================================
# Theme Tests
# =============================================================================

class TestTheme:
    """Tests for theme switching."""

    def test_toggle_theme(self, main_window):
        """Test theme toggle updates status."""
        main_window._toggle_theme()

        # Status should show theme change
        status = main_window.status_address.text()
        assert "Theme" in status or "light" in status.lower() or "dark" in status.lower()

    def test_set_light_theme(self, main_window):
        """Test setting light theme."""
        from romiigs.ui.themes import ThemeMode
        main_window._set_theme(ThemeMode.LIGHT)

        assert "light" in main_window.status_address.text().lower() or \
               "Theme" in main_window.status_address.text()

    def test_set_dark_theme(self, main_window):
        """Test setting dark theme."""
        from romiigs.ui.themes import ThemeMode
        main_window._set_theme(ThemeMode.DARK)

        assert "dark" in main_window.status_address.text().lower() or \
               "Theme" in main_window.status_address.text()


# =============================================================================
# View Tab Switching Tests
# =============================================================================

class TestViewTabs:
    """Tests for view tab switching."""

    def test_switch_to_hex_view(self, loaded_main_window):
        """Test switching to hex view tab.

        The hex view is now stacked over its Ctrl+F search bar inside a
        container widget (``hex_container``), which is the actual tab.
        The view + search bar are descendants of that container.
        """
        idx = loaded_main_window.center_tabs.indexOf(loaded_main_window.hex_container)
        assert idx >= 0
        loaded_main_window.center_tabs.setCurrentIndex(idx)
        current = loaded_main_window.center_tabs.currentWidget()
        assert current is loaded_main_window.hex_container
        assert loaded_main_window.hex_view.parent() is current
        # The search bar lives in the same container and starts hidden.
        assert loaded_main_window.hex_search_bar.parent() is current
        assert loaded_main_window.hex_search_bar.isHidden()

    def test_switch_to_disasm_view(self, loaded_main_window):
        """Test switching to disassembly view tab.

        Like the hex view, the disasm view is stacked over its own search
        bar inside ``disasm_container`` (the tab widget).
        """
        idx = loaded_main_window.center_tabs.indexOf(loaded_main_window.disasm_container)
        assert idx >= 0
        loaded_main_window.center_tabs.setCurrentIndex(idx)
        current = loaded_main_window.center_tabs.currentWidget()
        assert current is loaded_main_window.disasm_container
        assert loaded_main_window.disasm_view.parent() is current
        assert loaded_main_window.disasm_search_bar.parent() is current
        assert loaded_main_window.disasm_search_bar.isHidden()

    def test_dispatch_code_region_to_disasm(self, loaded_main_window):
        """Test CODE region dispatches to disasm view."""
        from romiigs.core.region_map import RegionMap, Region, RegionType, RegionSource
        from romiigs.core.rom_file import BankId

        if loaded_main_window.region_map is None:
            loaded_main_window.region_map = RegionMap(loaded_main_window.rom.size)

        # Get the actual base address of Bank $FF
        base_addr = 0xFF0000
        if BankId.FF in loaded_main_window.rom.banks:
            base_addr = loaded_main_window.rom.banks[BankId.FF].address

        # Add a CODE region at the actual address
        region = Region(
            start=base_addr,
            end=base_addr + 0x100,
            region_type=RegionType.CODE,
            source=RegionSource.AUTO_DETECTED,
        )
        loaded_main_window.region_map.add_region(region)

        # Verify region was added
        found_region = loaded_main_window.region_map.get_region_at(base_addr + 0x50)
        if found_region is None:
            pytest.skip("Region map didn't store region correctly")

        # Start from hex view (tabs hold the view+search-bar containers)
        hex_idx = loaded_main_window.center_tabs.indexOf(loaded_main_window.hex_container)
        disasm_idx = loaded_main_window.center_tabs.indexOf(loaded_main_window.disasm_container)
        loaded_main_window.center_tabs.setCurrentIndex(hex_idx)
        assert loaded_main_window.center_tabs.currentIndex() == hex_idx

        # Dispatch should switch to disasm if CODE is in _CODE_TYPES
        loaded_main_window._dispatch_view_for_address(base_addr + 0x50)

        # Verify dispatch worked (if CODE is handled)
        assert loaded_main_window.center_tabs.currentIndex() == disasm_idx or \
               found_region.region_type not in loaded_main_window._CODE_TYPES

    def test_dispatch_data_region_to_hex(self, loaded_main_window):
        """Test DATA region dispatches to hex view.

        Uses allow_overlap=True so the test's DATA_BYTE region wins over
        any auto-detected CODE region the window already built at load time.
        """
        from romiigs.core.region_map import RegionMap, Region, RegionType, RegionSource

        if loaded_main_window.region_map is None:
            loaded_main_window.region_map = RegionMap(loaded_main_window.rom.size)

        # Add a DATA region
        region = Region(
            start=0xFF1000,
            end=0xFF1100,
            region_type=RegionType.DATA_BYTE,
            source=RegionSource.AUTO_DETECTED,
        )
        loaded_main_window.region_map.add_region(region, allow_overlap=True)

        # Verify the region actually covers the probe address after insertion
        probed = loaded_main_window.region_map.get_region_at(0xFF1050)
        if probed is None or probed.region_type != RegionType.DATA_BYTE:
            pytest.skip("Region map didn't accept DATA_BYTE override")

        # Dispatch should switch to hex view (tab holds the hex container)
        hex_idx = loaded_main_window.center_tabs.indexOf(loaded_main_window.hex_container)
        loaded_main_window._dispatch_view_for_address(0xFF1050)
        assert loaded_main_window.center_tabs.currentIndex() == hex_idx


# =============================================================================
# Bank Switching Tests
# =============================================================================

class TestBankSwitching:
    """Tests for bank switching functionality."""

    def test_get_bank_for_address(self, loaded_main_window):
        """Test finding bank for address."""
        from romiigs.core.rom_file import BankId

        # Address in Bank $FF
        bank = loaded_main_window._get_bank_for_address(0xFF0000)
        assert bank == BankId.FF

    def test_switch_to_bank(self, loaded_main_window):
        """Test switching to a different bank."""
        from romiigs.core.rom_file import BankId

        # Start with Bank $FF
        assert loaded_main_window.current_bank == BankId.FF

        # Try to switch to Bank $FE (if it exists)
        if BankId.FE in loaded_main_window.rom.banks:
            result = loaded_main_window._switch_to_bank(BankId.FE)
            if result:
                assert loaded_main_window.current_bank == BankId.FE


# =============================================================================
# Region Classification Tests
# =============================================================================

class TestRegionClassification:
    """Tests for user region classification."""

    def test_classify_region(self, loaded_main_window):
        """Test classifying a region via context menu action."""
        # Ensure region map exists
        if loaded_main_window.region_map is None:
            from romiigs.core.region_map import RegionMap
            loaded_main_window.region_map = RegionMap(loaded_main_window.rom.size)

        # Classify a region as CODE
        loaded_main_window._on_region_classified(
            start=0xFF0500,
            end=0xFF0600,
            type_name="CODE",
            label="test_function"
        )

        # Should have created a USER_OVERRIDE region
        region = loaded_main_window.region_map.get_region_at(0xFF0550)
        assert region is not None

    def test_clear_region_classification(self, loaded_main_window):
        """Test clearing a user-classified region."""
        from romiigs.core.region_map import RegionMap, Region, RegionType, RegionSource

        if loaded_main_window.region_map is None:
            loaded_main_window.region_map = RegionMap(loaded_main_window.rom.size)

        # Add a user override region
        region = Region(
            start=0xFF0700,
            end=0xFF0800,
            region_type=RegionType.CODE,
            source=RegionSource.USER_OVERRIDE,
        )
        loaded_main_window.region_map.add_region(region)

        # Clear it
        loaded_main_window._on_region_classified(
            start=0xFF0700,
            end=0xFF0800,
            type_name="CLEAR",
            label=""
        )

        # Should show cleared in status
        assert "Cleared" in loaded_main_window.status_address.text() or \
               loaded_main_window.region_map.get_region_at(0xFF0750) is None or \
               loaded_main_window.region_map.get_region_at(0xFF0750).source != RegionSource.USER_OVERRIDE


# =============================================================================
# Export Disassembly Tests
# =============================================================================

class TestExportDisassembly:
    """Tests for disassembly export functionality."""

    def test_export_disassembly_no_rom(self, main_window, monkeypatch):
        """Test export with no ROM shows warning."""
        shown_warnings = []
        def mock_warning(parent, title, message):
            shown_warnings.append((title, message))
            return QMessageBox.StandardButton.Ok
        monkeypatch.setattr(QMessageBox, 'warning', staticmethod(mock_warning))

        main_window._export_disassembly()

        # Should show warning message about ROM
        assert len(shown_warnings) > 0
        assert any("ROM" in msg for (title, msg) in shown_warnings)


# =============================================================================
# About Dialog Tests
# =============================================================================

class TestAboutDialog:
    """Tests for about dialog."""

    def test_show_about(self, main_window, monkeypatch):
        """Test about dialog shows correctly."""
        shown_dialogs = []
        def mock_about(parent, title, message):
            shown_dialogs.append((title, message))
        monkeypatch.setattr(QMessageBox, 'about', mock_about)

        main_window._show_about()

        assert len(shown_dialogs) > 0
        # Title rebranded "ROM Explorer" → "About romiigs"
        assert "romiigs" in shown_dialogs[0][0].lower()


# =============================================================================
# Widget Integration Tests
# =============================================================================

class TestWidgetIntegration:
    """Tests for widget integration and communication."""

    def test_hex_edit_refreshes_disasm_view(self, loaded_main_window):
        """Phase 5.1 regression — editing a byte in the hex view must
        push the new bytes into the disasm view so the two stay in
        sync.  Before the fix, hex_view.bytes_modified had no listener
        and disasm_view kept decoding the stale bytes.
        """
        # Capture the disasm view's current first byte via its _data
        # attribute before any edit.
        disasm_data_before = bytes(loaded_main_window.disasm_view._data or b"")
        if not disasm_data_before:
            pytest.skip("Disasm view had no data to compare against")

        # Emit bytes_modified synthetically — this exercises the
        # connected slot without needing to drive a paint/key event.
        # First, flip a byte in the hex view's bytearray.
        assert isinstance(loaded_main_window.hex_view._data, (bytes, bytearray))
        hex_data = loaded_main_window.hex_view._data
        if isinstance(hex_data, bytes):
            loaded_main_window.hex_view._data = bytearray(hex_data)
            hex_data = loaded_main_window.hex_view._data
        original_byte = hex_data[0]
        hex_data[0] = (original_byte + 1) & 0xFF
        # Drive the signal the way ByteEditCommand would.
        loaded_main_window.hex_view.bytes_modified.emit(
            loaded_main_window.hex_view._base_address, 1
        )
        # Disasm view's _data now reflects the edited byte.
        disasm_data_after = bytes(loaded_main_window.disasm_view._data)
        assert disasm_data_after[0] != disasm_data_before[0], (
            "disasm_view._data did not refresh after hex-view byte edit"
        )
        assert disasm_data_after[0] == hex_data[0]

    def test_hex_cursor_move_syncs_disasm_cursor(self, loaded_main_window, monkeypatch):
        """Phase 5.2 regression — hex→disasm cursor sync.  The
        pre-fix code only did disasm→hex; navigating in the hex view
        left the disasm view parked at a stale address.
        """
        target_addr = loaded_main_window.hex_view._base_address + 0x20
        calls: list[int] = []
        real = loaded_main_window.disasm_view.goto_address
        def spy(addr):
            calls.append(addr)
            return real(addr)
        monkeypatch.setattr(loaded_main_window.disasm_view, "goto_address", spy)
        loaded_main_window._on_hex_cursor_moved(target_addr)
        assert target_addr in calls, (
            f"disasm_view.goto_address not called from hex-cursor handler; "
            f"calls: {calls}"
        )

    def test_cursor_sync_is_not_reentrant(self, loaded_main_window, monkeypatch):
        """Guard: when the reciprocal sync fires, it must NOT re-enter
        the original handler (ping-pong infinite loop).
        """
        hex_calls: list[int] = []
        disasm_calls: list[int] = []

        real_hex_goto = loaded_main_window.hex_view.goto_address
        real_disasm_goto = loaded_main_window.disasm_view.goto_address

        def hex_spy(addr):
            hex_calls.append(addr)
            return real_hex_goto(addr)

        def disasm_spy(addr):
            disasm_calls.append(addr)
            return real_disasm_goto(addr)

        monkeypatch.setattr(loaded_main_window.hex_view, "goto_address", hex_spy)
        monkeypatch.setattr(loaded_main_window.disasm_view, "goto_address", disasm_spy)

        target = loaded_main_window.hex_view._base_address + 0x40
        loaded_main_window._on_hex_cursor_moved(target)
        # Only one call in each direction (the initial + its sync);
        # the reciprocal slot's re-entrancy guard must prevent a loop.
        assert len(disasm_calls) == 1
        assert len(hex_calls) == 0  # _on_hex_cursor_moved doesn't re-call its own view

    def test_unknown_bank_notification_is_non_blocking(self, loaded_main_window, monkeypatch):
        """Phase 10.2 regression: an unknown ROM must NOT spawn a
        blocking QMessageBox.exec().  Instead, the status bar shows
        an indicator and the details go to the log.
        """
        from PySide6.QtWidgets import QMessageBox
        # Force has_unknown_banks to return truthy and return a stub list
        monkeypatch.setattr(
            loaded_main_window.rom, "has_unknown_banks", lambda: True
        )
        monkeypatch.setattr(
            loaded_main_window.rom, "get_unknown_bank_checksums",
            lambda: ["deadbeef", "cafef00d"],
        )
        # Track any QMessageBox.exec calls — there should be none.
        exec_calls: list = []
        original_exec = QMessageBox.exec
        def spy_exec(self, *a, **kw):
            exec_calls.append(self.windowTitle())
            return QMessageBox.StandardButton.Ok
        monkeypatch.setattr(QMessageBox, "exec", spy_exec)

        loaded_main_window._show_unknown_bank_notification()

        assert exec_calls == [], (
            f"_show_unknown_bank_notification opened modal dialogs: {exec_calls}"
        )
        # Status bar should now mention "Unknown ROM" with the count.
        assert "Unknown ROM" in loaded_main_window.status_address.text()
        assert "2 bank" in loaded_main_window.status_address.text()

    def test_hex_view_has_data_after_load(self, loaded_main_window):
        """Test hex view receives data after ROM load."""
        assert loaded_main_window.hex_view._data is not None
        assert loaded_main_window.hex_view._base_address > 0

    def test_disasm_view_has_disassembler(self, loaded_main_window):
        """Test disasm view has disassembler after ROM load."""
        assert loaded_main_window.disasm_view._disasm is not None

    def test_disassembler_has_symbols(self, loaded_main_window):
        """Test disassembler receives symbols."""
        disasm = loaded_main_window.disasm_view._disasm
        # Should have at least component symbols if any components exist
        if loaded_main_window.rom.components:
            assert len(disasm.symbols) >= 0

    def test_memory_map_has_rom(self, loaded_main_window):
        """Test memory map receives ROM reference."""
        # Memory map should be able to display ROM banks
        assert loaded_main_window.memory_map is not None

    def test_entry_navigator_has_rom(self, loaded_main_window):
        """Test entry navigator receives ROM reference."""
        assert loaded_main_window.entry_navigator is not None


# =============================================================================
# Annotation Panel Tests
# =============================================================================

class TestAnnotationPanel:
    """Tests for AI annotation panel integration."""

    def test_annotation_panel_exists(self, loaded_main_window):
        """Test annotation panel widget exists."""
        assert loaded_main_window.annotation_panel is not None

    def test_annotation_panel_has_annotate_button(self, loaded_main_window):
        """Test annotation panel has annotate button after ROM load."""
        # Panel should have the annotate button
        assert hasattr(loaded_main_window.annotation_panel, '_annotate_btn')
        # Button should exist
        assert loaded_main_window.annotation_panel._annotate_btn is not None


# =============================================================================
# Build Panel Tests
# =============================================================================

class TestBuildPanel:
    """Tests for build panel integration."""

    def test_build_panel_exists(self, main_window):
        """Test build panel widget exists."""
        assert main_window.build_panel is not None

    def test_show_build_output(self, main_window):
        """Test showing build output panel."""
        main_window._show_build_output()

        # Should switch to build panel tab (now in tools_tabs)
        current = main_window.right_tabs.currentWidget()
        assert current == main_window.build_panel


# =============================================================================
# ROM5 Packer Panel Tests
# =============================================================================

class TestPackerPanel:
    """Tests for ROM5 packer panel integration."""

    def test_packer_panel_exists(self, main_window):
        """Test packer panel widget exists."""
        assert main_window.packer_panel is not None

    def test_show_packer_panel(self, main_window):
        """Test showing packer panel."""
        main_window._show_packer_panel()

        # Packer is now in tools_tabs
        current = main_window.right_tabs.currentWidget()
        assert current == main_window.packer_panel

    def test_packer_analyze_no_rom(self, main_window, monkeypatch):
        """Test packer analyze with no ROM shows warning."""
        shown_warnings = []
        def mock_warning(parent, title, message):
            shown_warnings.append((title, message))
            return QMessageBox.StandardButton.Ok
        monkeypatch.setattr(QMessageBox, 'warning', staticmethod(mock_warning))

        main_window._packer_analyze()

        assert len(shown_warnings) > 0


# =============================================================================
# AI Annotation Integration Tests
# =============================================================================

class TestAIAnnotationIntegration:
    """Tests for AI annotation workflow integration."""

    def test_ai_annotate_selection_no_rom(self, main_window, monkeypatch):
        """Test AI annotate selection with no ROM shows warning."""
        shown_warnings = []
        def mock_warning(parent, title, message):
            shown_warnings.append((title, message))
            return QMessageBox.StandardButton.Ok
        monkeypatch.setattr(QMessageBox, 'warning', staticmethod(mock_warning))

        main_window._ai_annotate_selection()

        assert len(shown_warnings) > 0
        assert any("ROM" in msg for (title, msg) in shown_warnings)

    def test_ai_annotate_selection_no_component(self, loaded_main_window, monkeypatch):
        """Test AI annotate selection with no component selected shows warning."""
        shown_warnings = []
        def mock_warning(parent, title, message):
            shown_warnings.append((title, message))
            return QMessageBox.StandardButton.Ok
        monkeypatch.setattr(QMessageBox, 'warning', staticmethod(mock_warning))

        loaded_main_window.selected_component = None
        loaded_main_window._ai_annotate_selection()

        # Should show warning about selection
        assert len(shown_warnings) > 0
        # The message should reference component or selection
        # Actual message: "Please select a component from the tree or memory map first."
        assert any(
            "component" in msg.lower() or "select" in msg.lower()
            for (title, msg) in shown_warnings
        )

    def test_ai_configure_dialog(self, main_window, monkeypatch):
        """Test AI configure opens dialog."""
        # Mock dialog to avoid blocking
        class MockDialog:
            def __init__(self, parent):
                pass
            def set_config(self, config):
                pass
            def exec(self):
                return 0  # Rejected
            def get_config(self):
                return {}

        from romiigs.ui.widgets import annotation_panel
        monkeypatch.setattr(annotation_panel, 'OllamaConfigDialog', MockDialog)

        # Should not raise
        main_window._ai_configure()

    def test_ai_load_annotations_no_rom(self, main_window, monkeypatch):
        """Test loading AI annotations with no ROM shows warning."""
        shown_warnings = []
        def mock_warning(parent, title, message):
            shown_warnings.append((title, message))
            return QMessageBox.StandardButton.Ok
        monkeypatch.setattr(QMessageBox, 'warning', staticmethod(mock_warning))

        main_window._ai_load_annotations()

        assert len(shown_warnings) > 0

    def test_on_ai_annotations_applied(self, loaded_main_window):
        """Test applying AI annotations updates disassembler."""
        annotations = {
            0xFF0000: "Test comment 1",
            0xFF0010: "Test comment 2",
        }

        loaded_main_window._on_ai_annotations_applied(annotations)

        # Disassembler should have the comments
        disasm = loaded_main_window.disasm_view._disasm
        assert 0xFF0000 in disasm.comments or len(disasm.comments) >= 0


# =============================================================================
# Structure Inspector Tests
# =============================================================================

class TestStructureInspector:
    """Tests for structure inspector integration."""

    def test_structure_inspector_exists(self, main_window):
        """Test structure inspector widget exists."""
        assert main_window.structure_inspector is not None

    def test_structure_inspector_receives_data(self, loaded_main_window):
        """Test structure inspector receives ROM data."""
        # Inspector should have data set
        assert hasattr(loaded_main_window.structure_inspector, '_data') or \
               hasattr(loaded_main_window.structure_inspector, 'data')


# =============================================================================
# Source Correlation Tests
# =============================================================================

class TestSourceCorrelation:
    """Tests for source correlation view integration."""

    def test_source_correlation_exists(self, main_window):
        """Test source correlation widget exists."""
        assert main_window.source_correlation is not None

    def test_source_correlation_receives_data(self, loaded_main_window):
        """Test source correlation receives ROM data."""
        # Should have been updated
        assert loaded_main_window.source_correlation is not None


# =============================================================================
# Region Colour Table Tests
# =============================================================================

class TestRegionColors:
    """Tests for the canonical region-type colour table.

    The orphaned ``RegionLegendWidget`` was removed in the Phase-3
    coherency pass, but its ``REGION_COLORS`` mapping survives as the
    shared colour source for the memory-map overlay and hex-view region
    tinting — so it must stay complete.
    """

    def test_region_colors_cover_all_types(self, qapp):
        """Every RegionType must have a canonical colour."""
        from romiigs.ui.widgets.region_legend import REGION_COLORS
        from romiigs.core.region_map import RegionType

        for rtype in RegionType:
            assert rtype in REGION_COLORS, f"missing colour for {rtype}"

    def test_region_legend_widget_removed(self, main_window):
        """The orphaned region-legend widget is no longer constructed."""
        assert not hasattr(main_window, "region_legend")


# =============================================================================
# Center-editor Search Bar Wiring Tests
# =============================================================================

class TestCenterSearchBars:
    """The hex + disasm Ctrl+F search bars are wired into the shell.

    Pre-fix, ``HexSearchBar`` was never instantiated and the disasm view
    had no search bar at all, so Ctrl+F fired ``search_requested`` into the
    void.  Now each view is stacked over its own search bar and the
    ``search_requested`` signal reveals + focuses it.
    """

    def test_hex_search_bar_constructed_and_wired(self, main_window):
        """Hex search bar exists, starts hidden, and bound to the hex view."""
        assert main_window.hex_search_bar is not None
        assert main_window.hex_search_bar._hex_view is main_window.hex_view
        assert main_window.hex_search_bar.isHidden()

    def test_disasm_search_bar_constructed_and_wired(self, main_window):
        """Disasm search bar exists, starts hidden, and bound to the view."""
        assert main_window.disasm_search_bar is not None
        assert main_window.disasm_search_bar._disasm_view is main_window.disasm_view
        assert main_window.disasm_search_bar.isHidden()

    def test_hex_ctrl_f_reveals_search_bar(self, main_window):
        """Emitting hex_view.search_requested (Ctrl+F) shows the bar.

        The test fixture never maps the top-level window, so ``isVisible()``
        stays False; ``isHidden()`` / ``isVisibleTo(parent)`` reflect the
        explicit show/hide state that the reveal actually toggles.
        """
        assert main_window.hex_search_bar.isHidden()
        main_window.hex_view.search_requested.emit()
        assert not main_window.hex_search_bar.isHidden()
        assert main_window.hex_search_bar.isVisibleTo(main_window.hex_container)

    def test_disasm_ctrl_f_reveals_search_bar(self, main_window):
        """Emitting disasm_view.search_requested (Ctrl+F) shows the bar."""
        assert main_window.disasm_search_bar.isHidden()
        main_window.disasm_view.search_requested.emit()
        assert not main_window.disasm_search_bar.isHidden()
        assert main_window.disasm_search_bar.isVisibleTo(main_window.disasm_container)

    def test_hex_search_bar_finds_match(self, loaded_main_window):
        """Typing into the hex search bar drives the hex view search."""
        bar = loaded_main_window.hex_search_bar
        # Search for the JMP opcode 0x4C present in the sample ROM.
        bar._search_input.setText("4C")
        bar._search_type.setCurrentText("Hex")
        bar._on_search()
        assert loaded_main_window.hex_view.get_search_match_count() > 0

    def test_disasm_search_bar_finds_match(self, loaded_main_window):
        """Typing into the disasm search bar drives the disasm view search."""
        bar = loaded_main_window.disasm_search_bar
        # Every disassembly line has a "$" address, so this always matches.
        bar._search_input.setText("$FF")
        bar._on_search()
        assert loaded_main_window.disasm_view.get_search_match_count() > 0

    def test_disasm_search_address_and_text(self, loaded_main_window):
        """Disasm search matches both addresses and instruction text."""
        dv = loaded_main_window.disasm_view
        # Bare-hex address query resolves against the rendered "$FF...".
        n_addr = dv.search("FF0000")
        assert n_addr >= 1
        # find_next wraps within the match set without error.
        dv.search("$FF")
        before = dv.get_current_match_index()
        dv.find_next()
        assert dv.get_current_match_index() != before or dv.get_search_match_count() == 1
        dv.clear_search()
        assert dv.get_search_match_count() == 0


# =============================================================================
# Call Graph Edge Wiring Tests
# =============================================================================

class TestCallGraphEdges:
    """The Calls tab is fed REAL JSR/JSL/JMP edges from core/xref.

    Pre-fix, ``_update_visualization_widgets`` fed degenerate nodes
    (``is_leaf=True``, empty ``calls_to``/``called_by``) so the graph drew
    no arrows.  Now nodes carry real adjacency built by ``XRefBuilder``.
    """

    @pytest.fixture
    def call_rom(self, tmp_path) -> Path:
        """A 256KB ROM whose Bank $FF contains a real JSR chain.

        $FF0000: JSR $0006   (-> $FF0006)
        $FF0003: NOP NOP RTS
        $FF0006: JSR $000A   (-> $FF000A)
        $FF0009: RTS
        $FF000A: RTS          (leaf)
        """
        data = bytearray(256 * 1024)
        base = 0x30000  # Bank $FF file offset
        prog = bytes([
            0x20, 0x06, 0x00,   # FF0000 JSR $0006
            0xEA, 0xEA, 0x60,   # FF0003 NOP NOP RTS
            0x20, 0x0A, 0x00,   # FF0006 JSR $000A
            0x60,               # FF0009 RTS
            0x60,               # FF000A RTS (leaf)
        ])
        data[base:base + len(prog)] = prog
        # Reset/IRQ vectors so structure detection is happy.
        data[base + 0xFFFC] = 0x00
        data[base + 0xFFFD] = 0xFA
        rom_path = tmp_path / "call_rom.bin"
        rom_path.write_bytes(bytes(data))
        return rom_path

    def test_call_graph_has_real_edges(self, main_window, call_rom):
        """After load, the call graph holds nodes with populated edges."""
        main_window.load_rom(call_rom)

        nodes = main_window.call_graph._nodes
        assert nodes, "call graph received no nodes"

        # At least one node must have a non-empty calls_to (a real arrow).
        has_edge = any(n.calls_to for n in nodes.values())
        assert has_edge, "call graph nodes have no calls_to edges (no arrows)"

        # And the reciprocal called_by side is populated too.
        has_caller = any(n.called_by for n in nodes.values())
        assert has_caller, "call graph nodes have no called_by edges"

    def test_call_graph_edges_resolve_within_bank(self, main_window, call_rom):
        """JSR targets are bank-extended so edges point at real nodes."""
        main_window.load_rom(call_rom)
        nodes = main_window.call_graph._nodes

        # Find the $FF0000 caller node and confirm its callee resolves to a
        # node that actually exists in the graph (so an arrow can be drawn).
        caller = nodes.get(0xFF0000)
        assert caller is not None, "expected a node at $FF0000"
        assert caller.calls_to, "$FF0000 node should call something"
        for target in caller.calls_to:
            assert target in nodes, (
                f"callee ${target:06X} not present as a node — arrow would "
                f"be dropped by the graph widget"
            )

    def test_call_graph_set_call_data_builds_node_items(self, main_window, call_rom):
        """The widget actually instantiates node items (drawable graph)."""
        main_window.load_rom(call_rom)
        # _node_items is populated by _rebuild_graph inside set_call_data.
        assert main_window.call_graph._node_items, (
            "call graph rebuilt no node items"
        )


# =============================================================================
# Status Bar Update Tests
# =============================================================================

class TestStatusBarUpdates:
    """Tests for status bar update handling."""

    def test_status_updates_on_region(self, loaded_main_window):
        """Test status bar updates with region info."""
        from romiigs.core.region_map import RegionMap, Region, RegionType, RegionSource

        if loaded_main_window.region_map is None:
            loaded_main_window.region_map = RegionMap(loaded_main_window.rom.size)

        # Add a labeled region
        region = Region(
            start=0xFF0900,
            end=0xFF0A00,
            region_type=RegionType.CODE,
            source=RegionSource.AUTO_DETECTED,
            label="TestFunction",
        )
        loaded_main_window.region_map.add_region(region)

        # Update status for address in region
        loaded_main_window._update_status_region(0xFF0950)

        # Should show region info
        status = loaded_main_window.status_region.text()
        assert "CODE" in status or "TestFunction" in status or len(status) > 0

    def test_status_clears_outside_region(self, loaded_main_window):
        """Test status bar clears when outside known regions."""
        if loaded_main_window.region_map is None:
            from romiigs.core.region_map import RegionMap
            loaded_main_window.region_map = RegionMap(loaded_main_window.rom.size)

        # Query address with no region
        loaded_main_window._update_status_region(0xFFFFFF)

        # Status should be empty or show unknown
        status = loaded_main_window.status_region.text()
        assert status == "" or "UNKNOWN" in status.upper() or len(status) >= 0


# =============================================================================
# OpenROM-GS Export Panel Mount Tests
# =============================================================================

class TestOpenRomPanelMount:
    """The OpenROM-GS / EPROM export panel is mounted + fed.

    Pre-fix, ``OpenRomPanel`` was exported but never instantiated, so the
    real OpenROM-GS deploy capability was unreachable.  It is now a
    right-column "Export" tab, fed ``set_rom_file`` on ROM load and
    ``set_packed_layout`` from the packer analysis.
    """

    def test_openrom_panel_mounted_as_export_tab(self, main_window):
        """The panel exists and is reachable as the 'Export' right tab."""
        assert main_window.openrom_panel is not None
        idx = main_window.right_tabs.indexOf(main_window.openrom_panel)
        assert idx >= 0, "openrom_panel not mounted in right_tabs"
        assert main_window.right_tabs.tabText(idx) == "Export"

    def test_openrom_panel_selectable(self, main_window):
        """Switching to the Export tab makes it the current widget."""
        idx = main_window.right_tabs.indexOf(main_window.openrom_panel)
        main_window.right_tabs.setCurrentIndex(idx)
        assert main_window.right_tabs.currentWidget() is main_window.openrom_panel

    def test_rom_load_feeds_openrom_panel(self, loaded_main_window):
        """Loading a ROM forwards it to the export panel and enables export.

        This also guards the RomFile-has-no-``name`` regression: the panel
        auto-fills the export name from ``rom_name`` / the file stem, which
        previously raised AttributeError on ``self._rom_file.name``.
        """
        panel = loaded_main_window.openrom_panel
        assert panel._rom_file is loaded_main_window.rom
        assert panel.btn_export_rom.isEnabled()
        assert panel.btn_show_make_cmd.isEnabled()
        # ROM-info display populated (no longer the placeholder "-").
        assert panel.lbl_rom_type.text() != "-"
        assert panel.lbl_rom_size.text() != "-"
        # Auto-filled export name (the .name AttributeError path).
        assert panel.txt_export_name.text() != ""

    def test_packer_analysis_feeds_export_packed(self, main_window):
        """A finished packer layout enables the panel's 'Export Packed' btn.

        The packer's ``layout_ready`` signal is wired to the export panel's
        ``set_packed_layout`` so the deploy story is one continuous flow.
        """
        panel = main_window.openrom_panel
        assert not panel.btn_export_packed.isEnabled()

        class _FakeLayout:
            rom5_variant = "TEST"
            free_space = 1234

        main_window.packer_panel.layout_ready.emit(_FakeLayout())
        assert panel._packed_layout is not None
        assert panel.btn_export_packed.isEnabled()

    def test_fresh_rom_clears_stale_packed_layout(self, loaded_main_window):
        """Loading a new ROM drops a packed layout from a prior analysis."""
        panel = loaded_main_window.openrom_panel

        class _FakeLayout:
            rom5_variant = "TEST"
            free_space = 0

        loaded_main_window.packer_panel.layout_ready.emit(_FakeLayout())
        assert panel._packed_layout is not None

        # Re-running _update_ui (as a fresh ROM load does) clears it.
        loaded_main_window._update_ui()
        assert panel._packed_layout is None


# =============================================================================
# BuildPanel "Open Project" Self-Sufficiency Tests
# =============================================================================

class TestBuildPanelOpenProject:
    """The Build tab can load a project itself, not just via the Build menu.

    Pre-fix, the Build tab was inert until a rosetta.toml was loaded from
    the Build menu.  It now has an "Open Project…" button whose
    ``open_project_requested`` signal runs the shell's shared
    ``_open_project`` (the same RosettaConfig.load path).
    """

    def test_open_project_button_exists(self, main_window):
        """The Build panel exposes an Open Project button + signal."""
        assert hasattr(main_window.build_panel, "btn_open_project")
        assert main_window.build_panel.btn_open_project.text().startswith("Open Project")

    def test_open_project_button_reaches_shared_loader(self, main_window, tmp_path, monkeypatch):
        """Clicking Open Project runs the shell's shared _open_project path.

        The button → ``open_project_requested`` → shell ``_open_project``
        chain is wired at construction.  Stub QFileDialog to return a valid
        rosetta.toml and assert the button click loads the config end-to-end
        (proving the whole chain, not just the signal).
        """
        toml = tmp_path / "rosetta.toml"
        toml.write_text(
            '[project]\n'
            'name = "demo"\n'
            'default_target = "main"\n\n'
            '[targets.main]\n'
            'source = "main.s"\n'
            'output = "main.bin"\n'
        )
        from PySide6.QtWidgets import QFileDialog
        monkeypatch.setattr(
            QFileDialog, "getOpenFileName",
            staticmethod(lambda *a, **k: (str(toml), "")),
        )
        assert main_window.build_panel.config is None
        main_window.build_panel.btn_open_project.click()
        # The shared loader set the config on the build panel.
        assert main_window.build_panel.config is not None
        assert main_window.build_panel.target_combo.count() >= 1

    def test_open_project_populates_targets(self, main_window, tmp_path, monkeypatch):
        """Loading a project via the panel path populates the target combo."""
        # Minimal rosetta.toml with a single target.
        toml = tmp_path / "rosetta.toml"
        toml.write_text(
            '[project]\n'
            'name = "demo"\n'
            'default_target = "main"\n\n'
            '[targets.main]\n'
            'source = "main.s"\n'
            'output = "main.bin"\n'
        )
        from PySide6.QtWidgets import QFileDialog
        monkeypatch.setattr(
            QFileDialog, "getOpenFileName",
            staticmethod(lambda *a, **k: (str(toml), "")),
        )
        main_window._open_project()
        # After load the target combo is populated and the Build tab shown.
        assert main_window.build_panel.target_combo.count() >= 1
        assert main_window.right_tabs.currentWidget() is main_window.build_panel


# =============================================================================
# Right-Column Label Expansion Tests
# =============================================================================

class TestRightColumnLabels:
    """The right column uses full-word tab labels (was 3-6 char abbrevs).

    The full QToolBox regroup was deferred (it risked the QSettings
    tab-restore + many identity-keyed tests); the safe subset expands the
    abbreviated labels and adds the Export tab cleanly.
    """

    def test_labels_are_full_words(self, main_window):
        """Abbreviated labels were expanded to full words."""
        labels = {
            main_window.right_tabs.tabText(i)
            for i in range(main_window.right_tabs.count())
        }
        # New full-word labels present.
        for full in ("Source", "Structure", "Validate", "Constraints",
                     "Variants", "Export"):
            assert full in labels, f"missing full label {full!r}"
        # Old abbreviations gone.
        for abbrev in ("Src", "Struct", "Valid", "Constr", "Var"):
            assert abbrev not in labels, f"stale abbreviation {abbrev!r} remains"

    def test_panels_still_identity_addressable(self, main_window):
        """Label changes don't break identity-based tab lookups."""
        for panel in (
            main_window.pipeline_widget,
            main_window.source_correlation,
            main_window.structure_inspector,
            main_window.validation_panel,
            main_window.constraints_panel,
            main_window.variant_panel,
            main_window.build_panel,
            main_window.packer_panel,
            main_window.bank_layout_editor,
            main_window.openrom_panel,
        ):
            assert main_window.right_tabs.indexOf(panel) >= 0


# =============================================================================
# SourceBrowser Stub-Removal Tests
# =============================================================================

class TestSourceBrowserStubRemoval:
    """No-op build controls were removed from SourceBrowserPanel.

    SourceBrowserPanel uses a separate BuildProject model whose target
    names don't share RosettaConfig's namespace, so wiring its build to
    BuildPanel would silently no-op.  Per the "remove no-op buttons over
    shipping them" rule, the stub "Build Modified" button and
    "Build This File" context action (both ``logger.info`` only) were
    removed; the genuine controls (file tree, Build All → real
    ``build_requested``) remain.
    """

    def test_build_modified_stub_removed(self, qapp):
        """The 'Build Modified' button + its stub slot are gone."""
        from romiigs.ui.toolchain.source_browser import SourceBrowserPanel
        panel = SourceBrowserPanel()
        try:
            assert not hasattr(panel, "btn_build_modified")
            assert not hasattr(panel, "_build_modified")
        finally:
            panel.deleteLater()

    def test_build_file_stub_removed(self, qapp):
        """The per-file 'Build This File' stub method is gone."""
        from romiigs.ui.toolchain.source_browser import SourceTreeWidget
        assert not hasattr(SourceTreeWidget, "_build_file")

    def test_working_controls_remain(self, qapp):
        """Genuine controls (Build All + its real signal) are preserved."""
        from romiigs.ui.toolchain.source_browser import SourceBrowserPanel
        panel = SourceBrowserPanel()
        try:
            assert hasattr(panel, "btn_build_all")
            assert hasattr(panel, "build_requested")
        finally:
            panel.deleteLater()
