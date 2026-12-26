"""Main application window for ROM Explorer."""

from pathlib import Path
from typing import Optional

from PySide6.QtWidgets import (
    QMainWindow, QWidget, QVBoxLayout, QHBoxLayout, QSplitter,
    QDockWidget, QLabel, QStatusBar,
    QFileDialog, QMessageBox, QMenu, QMenuBar, QToolBar,
    QTabWidget, QFrame, QDialog,
)
from PySide6.QtCore import Qt, Slot, QSettings, QByteArray, QThread, Signal
from PySide6.QtGui import QAction, QKeySequence, QCloseEvent

from .. import __rosetta_version__
from ..core import (
    RomFile, RomType, BankId, Component, ComponentId, Disassembler,
    AnnotationLoader, RomAnnotations,
    Region, RegionMap, RegionType, RegionSource,
    DetectionEngine, RegionStorage, RegionLoader,
)
from ..core.rom_definitions import RomDefinitionLoader
from .editor.hex_view import HexViewWidget, HexSearchBar
from .editor.disasm_view import DisasmViewWidget, DisasmSearchBar
from .editor.source_editor import SourceEditorWidget
from .memory_map.map_widget import MemoryMapWidget
from .widgets.entry_navigator import EntryNavigatorWidget
from .widgets.function_browser import FunctionBrowserWidget
from .widgets.dependency_graph import DependencyGraphWidget
from .widgets.source_correlation import SourceCorrelationWidget
from .widgets.structure_inspector import StructureInspectorWidget
from .widgets.packer_panel import PackerPanel
from .widgets.rom_tree import RomTreeWidget
from .widgets.dashboard import DashboardWidget
from .widgets.call_graph import CallGraphWidget, CallNode
from .widgets.pipeline_widget import PipelineWidget
from .widgets.status_chips import StatusChipsWidget, CompactAddressWidget
from .widgets.doc_viewer import DocViewerWidget
from .widgets.validation_panel import ValidationPanel
from .widgets.patch_panel import PatchPanel
from .widgets.variant_panel import VariantPanel
from .widgets.bank_layout_editor import BankLayoutEditor
from .widgets.openrom_panel import OpenRomPanel
from .themes import ThemeManager, ThemeMode

from ..core.logging_config import get_logger

logger = get_logger(__name__)


class _DetectRegionsWorker(QThread):
    """Run DetectionEngine across every bank off the UI thread.

    MainWindow keeps a reference on `self._detect_worker` so Qt
    doesn't garbage-collect this thread before it emits finished.
    """

    progress = Signal(str)
    completed = Signal()

    def __init__(self, rom, region_map):
        super().__init__()
        self._rom = rom
        self._region_map = region_map

    def run(self):
        banks = list(self._rom.banks.items())
        total = len(banks)
        for idx, (bank_id, bank) in enumerate(banks, start=1):
            self.progress.emit(
                f"Detecting regions… bank {idx}/{total} (${bank.address:06X})"
            )
            engine = DetectionEngine(
                rom_data=bank.data,
                base_address=bank.address,
                region_map=self._region_map,
            )
            engine.run_all()
        self.completed.emit()


class MainWindow(QMainWindow):
    """Main application window."""

    def __init__(self):
        super().__init__()
        self.rom: Optional[RomFile] = None
        self.annotations: Optional[RomAnnotations] = None
        self.annotation_loader = AnnotationLoader()
        self.region_map: Optional[RegionMap] = None
        self._region_storage = RegionStorage()
        self._region_loader = RegionLoader()
        self._def_loader = RomDefinitionLoader()
        self.current_bank: Optional[BankId] = None  # Track which bank is displayed
        self.selected_component: Optional[Component] = None  # Track selected component
        self._last_build_success: Optional[bool] = None  # Track last ROM build result
        # Re-entrancy guard for the hex↔disasm cursor-sync handlers.
        # Each handler sets this before calling the other view's
        # goto_address so the reciprocal slot doesn't re-enter.
        self._syncing_cursor: bool = False
        self._setup_ui()
        self._setup_menus()
        self._setup_statusbar()
        self.setWindowTitle(f"Rosetta romiigs v{__rosetta_version__}")
        self.resize(1600, 900)  # Larger default for modern displays
        self._restore_settings()  # Restore saved window geometry and splitter sizes

    def _setup_ui(self):
        """Set up the main UI layout."""
        # Central widget with splitter
        central = QWidget()
        self.setCentralWidget(central)
        layout = QHBoxLayout(central)
        layout.setContentsMargins(4, 4, 4, 4)
        layout.setSpacing(4)

        # Main horizontal splitter: Left | Center | Right
        self.main_splitter = QSplitter(Qt.Horizontal)
        layout.addWidget(self.main_splitter)

        # ═══════════════════════════════════════════════════════════════
        # LEFT PANEL - Navigation (ROM structure, entry points, functions)
        # ═══════════════════════════════════════════════════════════════
        self._left_panel_width = 125  # Store width for restore (matches initial setSizes)
        self._left_panel_collapsed = False

        self.left_tabs = QTabWidget()
        self.left_tabs.setTabPosition(QTabWidget.West)  # Vertical tabs
        self.left_tabs.setMinimumWidth(60)  # Allow narrow resize
        self.main_splitter.addWidget(self.left_tabs)

        # Minimize tab (index 0) - click to collapse panel
        self._left_minimize_widget = QWidget()
        self.left_tabs.addTab(self._left_minimize_widget, "◀")
        self.left_tabs.tabBar().setTabToolTip(0, "Minimize panel")

        # ROM Tree tab - primary navigation
        self.tree = RomTreeWidget()
        self.tree.component_selected.connect(self._on_component_selected)
        self.tree.address_selected.connect(self._on_address_selected)
        self.left_tabs.addTab(self.tree, "ROM")

        # Entry Points tab
        self.entry_navigator = EntryNavigatorWidget()
        self.entry_navigator.address_selected.connect(self._on_address_selected)
        self.entry_navigator.doc_requested.connect(self._on_doc_requested)
        self.left_tabs.addTab(self.entry_navigator, "Entry")

        # Function Browser tab
        self.function_browser = FunctionBrowserWidget()
        self.function_browser.address_selected.connect(self._on_address_selected)
        self.function_browser.tool_selected.connect(self._on_tool_selected)
        self.left_tabs.addTab(self.function_browser, "Funcs")

        # Dependencies tab
        self.dependency_graph = DependencyGraphWidget()
        self.dependency_graph.tool_selected.connect(self._on_tool_selected)
        self.left_tabs.addTab(self.dependency_graph, "Deps")

        # Call Graph tab (navigation - moved from right panel)
        self.call_graph = CallGraphWidget()
        self.call_graph.function_selected.connect(self._on_call_graph_function_selected)
        self.call_graph.navigate_to_address.connect(self._on_address_selected)
        self.left_tabs.addTab(self.call_graph, "Calls")

        # Info/Dashboard tab (ROM statistics and metadata)
        self.dashboard = DashboardWidget()
        self.left_tabs.addTab(self.dashboard, "Info")

        # Handle minimize tab click
        self.left_tabs.currentChanged.connect(self._on_left_tab_changed)
        self.left_tabs.setCurrentIndex(1)  # Start on ROM tab

        # ═══════════════════════════════════════════════════════════════
        # CENTER PANEL - Memory map (always visible) + tabbed content
        # ═══════════════════════════════════════════════════════════════
        self._center_panel_width = 525  # Store width for restore (matches initial setSizes)
        self._center_panel_collapsed = False

        # Container widget for memory map + tabs
        self.center_widget = QWidget()
        center_layout = QVBoxLayout(self.center_widget)
        center_layout.setContentsMargins(0, 0, 0, 0)
        center_layout.setSpacing(0)
        self.main_splitter.addWidget(self.center_widget)

        # Memory Map always visible at top (auto-scales to fill width)
        self.memory_map = MemoryMapWidget()
        self.memory_map.address_clicked.connect(self._on_address_selected)
        self.memory_map.component_selected.connect(self._on_component_selected)
        self.memory_map.setMinimumHeight(80)
        self.memory_map.setMaximumHeight(150)  # Reasonable max for compact view
        center_layout.addWidget(self.memory_map)

        # Tabbed content below (vertical side tabs)
        self.center_tabs = QTabWidget()
        self.center_tabs.setTabPosition(QTabWidget.West)  # Vertical tabs
        center_layout.addWidget(self.center_tabs)

        # Minimize tab (index 0) - click to collapse panel
        self._center_minimize_widget = QWidget()
        self.center_tabs.addTab(self._center_minimize_widget, "◀")
        self.center_tabs.tabBar().setTabToolTip(0, "Minimize panel")

        # Hex View tab (index 1) — view stacked over a Ctrl+F search bar.
        self.hex_view = HexViewWidget()
        self.hex_view.address_changed.connect(self._on_hex_cursor_moved)
        self.hex_view.region_classified.connect(self._on_region_classified)
        # When the user edits bytes in hex view, the disasm view's
        # cached decoding is invalidated — wire it to refresh.  See
        # _on_bytes_modified.  bytes_modified fires for both single-byte
        # and range edits (paste, fill-with, multi-byte replace).
        self.hex_view.bytes_modified.connect(self._on_bytes_modified)

        self.hex_search_bar = HexSearchBar(self.hex_view)
        # Ctrl+F in the hex view reveals + focuses the search bar.
        self.hex_view.search_requested.connect(self._show_hex_search)

        self.hex_container = QWidget()
        hex_layout = QVBoxLayout(self.hex_container)
        hex_layout.setContentsMargins(0, 0, 0, 0)
        hex_layout.setSpacing(0)
        hex_layout.addWidget(self.hex_view, stretch=1)
        hex_layout.addWidget(self.hex_search_bar)
        self.center_tabs.addTab(self.hex_container, "Hex")

        # Disassembly View tab (index 2) — view stacked over a search bar.
        self.disasm_view = DisasmViewWidget()
        self.disasm_view.address_clicked.connect(self._on_disasm_cursor_moved)
        self.disasm_view.branch_clicked.connect(self._on_branch_followed)
        self.disasm_view.region_classified.connect(self._on_region_classified)
        self.disasm_view.ai_annotation_requested.connect(self._ai_annotate_range)

        self.disasm_search_bar = DisasmSearchBar(self.disasm_view)
        # Ctrl+F in the disasm view reveals + focuses the search bar.
        self.disasm_view.search_requested.connect(self._show_disasm_search)

        self.disasm_container = QWidget()
        disasm_layout = QVBoxLayout(self.disasm_container)
        disasm_layout.setContentsMargins(0, 0, 0, 0)
        disasm_layout.setSpacing(0)
        disasm_layout.addWidget(self.disasm_view, stretch=1)
        disasm_layout.addWidget(self.disasm_search_bar)
        self.center_tabs.addTab(self.disasm_container, "Disasm")

        # Source Editor tab (index 3)
        self.source_editor = SourceEditorWidget()
        self.source_editor.address_requested.connect(self._on_disasm_cursor_moved)
        self.center_tabs.addTab(self.source_editor, "Source")

        # Handle minimize tab click
        self.center_tabs.currentChanged.connect(self._on_center_tab_changed)
        self.center_tabs.setCurrentIndex(2)  # Start on Disasm tab

        # ═══════════════════════════════════════════════════════════════
        # RIGHT PANEL - Organized by pipeline stage workflow
        # Pipeline → Context → AI → Validate → Edit → Build
        # ═══════════════════════════════════════════════════════════════
        self._right_panel_width = 550  # Store width for restore (matches initial setSizes)
        self._right_panel_collapsed = False

        self.right_tabs = QTabWidget()
        self.right_tabs.setTabPosition(QTabWidget.West)  # Vertical tabs
        self.main_splitter.addWidget(self.right_tabs)

        # Minimize tab (index 0) - click to collapse panel
        self._right_minimize_widget = QWidget()
        self.right_tabs.addTab(self._right_minimize_widget, "◀")
        self.right_tabs.tabBar().setTabToolTip(0, "Minimize panel")

        # ─── PIPELINE: Progress tracking (replaces Over/Chart/Stats/Rgn) ───
        self.pipeline_widget = PipelineWidget()
        self.pipeline_widget.action_requested.connect(self._on_pipeline_action)
        self.right_tabs.addTab(self.pipeline_widget, "Progress")
        self.right_tabs.tabBar().setTabToolTip(1, "Pipeline progress & work queue")

        # ─── CONTEXT: Reference while working ───
        self.source_correlation = SourceCorrelationWidget()
        self.source_correlation.address_selected.connect(self._on_address_selected)
        self.source_correlation.source_file_opened.connect(self._on_source_file_opened)
        self.right_tabs.addTab(self.source_correlation, "Source")
        self.right_tabs.tabBar().setTabToolTip(2, "Source code correlation")

        self.doc_viewer = DocViewerWidget()
        self.doc_viewer.address_selected.connect(self._on_address_selected)
        self.right_tabs.addTab(self.doc_viewer, "Docs")
        self.right_tabs.tabBar().setTabToolTip(3, "Documentation reference")

        self.structure_inspector = StructureInspectorWidget()
        self.structure_inspector.address_selected.connect(self._on_address_selected)
        self.right_tabs.addTab(self.structure_inspector, "Structure")
        self.right_tabs.tabBar().setTabToolTip(4, "Data structure inspector")

        # ─── AI: Annotation assistance ───
        from .widgets.annotation_panel import AnnotationPanel
        self.annotation_panel = AnnotationPanel()
        self.annotation_panel.annotations_applied.connect(self._on_ai_annotations_applied)
        self.annotation_panel.section_header_applied.connect(self._on_ai_section_header_applied)
        self.annotation_panel.section_headers_applied.connect(self._on_ai_section_headers_applied)
        self.annotation_panel.file_headers_applied.connect(self._on_ai_file_headers_applied)
        self.annotation_panel.annotation_requested.connect(self._ai_annotate_selection)
        self.annotation_panel.annotate_component_requested.connect(self._ai_annotate_component)
        self.annotation_panel.annotate_full_rom_requested.connect(self._ai_annotate_full_rom)
        self.annotation_panel.load_annotations_requested.connect(self._ai_load_annotations)
        self.annotation_panel.review_completed.connect(self._on_ai_review_completed)
        # File headers are stored for metadata/documentation
        self._ai_file_headers: list[str] = []
        self.right_tabs.addTab(self.annotation_panel, "AI")
        self.right_tabs.tabBar().setTabToolTip(5, "AI annotation assistant")

        # ─── VALIDATE: Prove accuracy ───
        self.validation_panel = ValidationPanel()
        self.validation_panel.address_selected.connect(self._on_address_selected)
        self.validation_panel.validation_finished.connect(self._on_validation_finished)
        self.right_tabs.addTab(self.validation_panel, "Validate")
        self.right_tabs.tabBar().setTabToolTip(6, "Round-trip validation")

        # ─── EDIT: Modifications ───
        self.patch_panel = PatchPanel()
        self.patch_panel.address_selected.connect(self._on_address_selected)
        self.right_tabs.addTab(self.patch_panel, "Patch")
        self.right_tabs.tabBar().setTabToolTip(7, "ROM patches")

        from .widgets.constraints_panel import ConstraintsPanel
        self.constraints_panel = ConstraintsPanel()
        self.constraints_panel.address_selected.connect(self._on_address_selected)
        self.right_tabs.addTab(self.constraints_panel, "Constraints")
        self.right_tabs.tabBar().setTabToolTip(8, "Edit constraints")

        self.variant_panel = VariantPanel()
        self.variant_panel.address_selected.connect(self._on_address_selected)
        self.right_tabs.addTab(self.variant_panel, "Variants")
        self.right_tabs.tabBar().setTabToolTip(9, "ROM variants")

        # ─── BUILD: Output generation ───
        from .toolchain.build_panel import BuildPanel
        self.build_panel = BuildPanel()
        self.build_panel.navigate_to_file.connect(self._on_navigate_to_file)
        # The Build tab is self-sufficient: its "Open Project…" button runs
        # the same RosettaConfig.load path as the Build menu.
        self.build_panel.open_project_requested.connect(self._open_project)
        self.right_tabs.addTab(self.build_panel, "Build")
        self.right_tabs.tabBar().setTabToolTip(10, "Build toolchain")

        self.packer_panel = PackerPanel()
        self.packer_panel.rom_built.connect(self._on_rom_built)
        # Feed a finished packing analysis to the OpenROM exporter so the
        # "Export Packed ROM" action becomes available after Analyze.
        self.packer_panel.layout_ready.connect(self._on_packed_layout_ready)
        self.right_tabs.addTab(self.packer_panel, "Pack")
        self.right_tabs.tabBar().setTabToolTip(11, "Pack ROM image")

        self.bank_layout_editor = BankLayoutEditor()
        self.bank_layout_editor.address_selected.connect(self._on_address_selected)
        self.right_tabs.addTab(self.bank_layout_editor, "Layout")
        self.right_tabs.tabBar().setTabToolTip(12, "Bank layout editor")

        # ─── DEPLOY: OpenROM-GS / EPROM export ───
        self.openrom_panel = OpenRomPanel()
        self.openrom_panel.export_complete.connect(self._on_openrom_export_complete)
        self.right_tabs.addTab(self.openrom_panel, "Export")
        self.right_tabs.tabBar().setTabToolTip(
            13, "Export ROM image for OpenROM-GS / EPROM"
        )

        # Handle minimize tab click
        self.right_tabs.currentChanged.connect(self._on_right_tab_changed)
        self.right_tabs.setCurrentIndex(1)  # Start on Pipeline/Progress tab

        # ═══════════════════════════════════════════════════════════════
        # Set main splitter proportions (left:center:right ≈ 1:4.2:4.4).
        # These three values are the single source of truth for the panel
        # widths; the stored _left/_center/_right_panel_width restore
        # defaults above mirror them so a collapse+expand reflows to the
        # same geometry as first launch.
        # Left for navigation/deps, center for code, right for docs/context/tools.
        # Optimized for 4K displays with generous documentation panel.
        # ═══════════════════════════════════════════════════════════════
        self.main_splitter.setSizes([125, 525, 550])

    def _setup_menus(self):
        """Set up menu bar."""
        menubar = self.menuBar()

        # File menu
        file_menu = menubar.addMenu("&File")

        open_action = QAction("&Open ROM...", self)
        open_action.setShortcut(QKeySequence.Open)
        open_action.triggered.connect(self._open_rom)
        file_menu.addAction(open_action)

        download_action = QAction("&Download ROM...", self)
        download_action.triggered.connect(self._download_rom)
        file_menu.addAction(download_action)

        save_action = QAction("&Save", self)
        save_action.setShortcut(QKeySequence.Save)
        save_action.triggered.connect(self._save_rom)
        file_menu.addAction(save_action)

        save_as_action = QAction("Save &As...", self)
        save_as_action.setShortcut(QKeySequence.SaveAs)
        save_as_action.triggered.connect(self._save_rom_as)
        file_menu.addAction(save_as_action)

        file_menu.addSeparator()

        export_disasm_action = QAction("&Export Disassembly...", self)
        export_disasm_action.setShortcut(QKeySequence("Ctrl+E"))
        export_disasm_action.triggered.connect(self._export_disassembly)
        file_menu.addAction(export_disasm_action)

        file_menu.addSeparator()

        exit_action = QAction("E&xit", self)
        exit_action.setShortcut(QKeySequence.Quit)
        exit_action.triggered.connect(self.close)
        file_menu.addAction(exit_action)

        # View menu
        view_menu = menubar.addMenu("&View")

        goto_action = QAction("&Go to Address...", self)
        goto_action.setShortcut(QKeySequence("Ctrl+G"))
        goto_action.triggered.connect(self._goto_address)
        view_menu.addAction(goto_action)

        view_menu.addSeparator()

        # Theme submenu
        theme_menu = view_menu.addMenu("&Theme")

        light_theme_action = QAction("&Light", self)
        light_theme_action.triggered.connect(lambda: self._set_theme(ThemeMode.LIGHT))
        theme_menu.addAction(light_theme_action)

        dark_theme_action = QAction("&Dark", self)
        dark_theme_action.triggered.connect(lambda: self._set_theme(ThemeMode.DARK))
        theme_menu.addAction(dark_theme_action)

        toggle_theme_action = QAction("&Toggle Theme", self)
        toggle_theme_action.setShortcut(QKeySequence("Ctrl+T"))
        toggle_theme_action.triggered.connect(self._toggle_theme)
        view_menu.addAction(toggle_theme_action)

        view_menu.addSeparator()

        # Navigation shortcuts (indices: 0=minimize, 1=Hex, 2=Disasm, 3=Source)
        # Memory map is always visible at top, toggle its visibility
        map_view_action = QAction("Toggle &Memory Map", self)
        map_view_action.setShortcut(QKeySequence("Ctrl+1"))
        map_view_action.triggered.connect(lambda: self.memory_map.setVisible(not self.memory_map.isVisible()))
        view_menu.addAction(map_view_action)

        hex_view_action = QAction("Show &Hex View", self)
        hex_view_action.setShortcut(QKeySequence("Ctrl+2"))
        hex_view_action.triggered.connect(lambda: self.center_tabs.setCurrentIndex(1))
        view_menu.addAction(hex_view_action)

        disasm_view_action = QAction("Show &Disassembly View", self)
        disasm_view_action.setShortcut(QKeySequence("Ctrl+3"))
        disasm_view_action.triggered.connect(lambda: self.center_tabs.setCurrentIndex(2))
        view_menu.addAction(disasm_view_action)

        source_editor_action = QAction("Show &Source Editor", self)
        source_editor_action.setShortcut(QKeySequence("Ctrl+4"))
        source_editor_action.triggered.connect(lambda: self.center_tabs.setCurrentIndex(3))
        view_menu.addAction(source_editor_action)

        view_menu.addSeparator()

        dashboard_action = QAction("Show &Info", self)
        dashboard_action.setShortcut(QKeySequence("Ctrl+5"))
        dashboard_action.triggered.connect(lambda: self.left_tabs.setCurrentWidget(self.dashboard))
        view_menu.addAction(dashboard_action)

        pipeline_action = QAction("Show &Pipeline Progress", self)
        pipeline_action.setShortcut(QKeySequence("Ctrl+6"))
        pipeline_action.triggered.connect(lambda: self.right_tabs.setCurrentWidget(self.pipeline_widget))
        view_menu.addAction(pipeline_action)

        call_graph_action = QAction("Show &Call Graph", self)
        call_graph_action.setShortcut(QKeySequence("Ctrl+7"))
        call_graph_action.triggered.connect(lambda: self.left_tabs.setCurrentWidget(self.call_graph))
        view_menu.addAction(call_graph_action)

        view_menu.addSeparator()

        source_action = QAction("Show So&urce Correlation", self)
        source_action.setShortcut(QKeySequence("Ctrl+8"))
        source_action.triggered.connect(lambda: self.right_tabs.setCurrentWidget(self.source_correlation))
        view_menu.addAction(source_action)

        ai_action = QAction("Show &AI Annotation", self)
        ai_action.setShortcut(QKeySequence("Ctrl+9"))
        ai_action.triggered.connect(lambda: self.right_tabs.setCurrentWidget(self.annotation_panel))
        view_menu.addAction(ai_action)

        docs_action = QAction("Show &Documentation", self)
        docs_action.setShortcut(QKeySequence("F1"))
        docs_action.triggered.connect(lambda: self.right_tabs.setCurrentWidget(self.doc_viewer))
        view_menu.addAction(docs_action)

        view_menu.addSeparator()

        # Panel collapse toggles
        toggle_left_action = QAction("Toggle &Left Panel", self)
        toggle_left_action.setShortcut(QKeySequence("Ctrl+["))
        toggle_left_action.triggered.connect(self._toggle_left_panel)
        view_menu.addAction(toggle_left_action)

        toggle_center_action = QAction("Toggle &Center Panel", self)
        toggle_center_action.setShortcut(QKeySequence("Ctrl+]"))
        toggle_center_action.triggered.connect(self._toggle_center_panel)
        view_menu.addAction(toggle_center_action)

        toggle_right_action = QAction("Toggle &Right Panel", self)
        toggle_right_action.setShortcut(QKeySequence("Ctrl+\\"))
        toggle_right_action.triggered.connect(self._toggle_right_panel)
        view_menu.addAction(toggle_right_action)

        region_overlay_action = QAction("Toggle Region &Overlay", self)
        region_overlay_action.setShortcut(QKeySequence("Ctrl+Shift+R"))
        region_overlay_action.triggered.connect(self._toggle_region_overlay)
        view_menu.addAction(region_overlay_action)

        # Tools menu
        tools_menu = menubar.addMenu("&Tools")

        compare_action = QAction("&Compare ROMs...", self)
        compare_action.triggered.connect(self._compare_roms)
        tools_menu.addAction(compare_action)

        extract_action = QAction("&Extract Component...", self)
        extract_action.triggered.connect(self._extract_component)
        tools_menu.addAction(extract_action)

        tools_menu.addSeparator()

        validate_action = QAction("&Validate Signatures...", self)
        validate_action.triggered.connect(self._validate_signatures)
        tools_menu.addAction(validate_action)

        tools_menu.addSeparator()

        detect_regions_action = QAction("Detect &Regions", self)
        detect_regions_action.setShortcut(QKeySequence("Ctrl+R"))
        detect_regions_action.triggered.connect(self._detect_regions)
        tools_menu.addAction(detect_regions_action)

        save_regions_action = QAction("Save Region &Map", self)
        save_regions_action.triggered.connect(self._save_region_map)
        tools_menu.addAction(save_regions_action)

        load_regions_action = QAction("&Load Region Map", self)
        load_regions_action.triggered.connect(self._load_region_map)
        tools_menu.addAction(load_regions_action)

        load_listing_action = QAction("Load Lis&ting File...", self)
        load_listing_action.triggered.connect(self._load_listing_file)
        tools_menu.addAction(load_listing_action)

        # AI Annotation submenu
        tools_menu.addSeparator()
        ai_menu = tools_menu.addMenu("AI &Annotation")

        ai_annotate_selection = QAction("Annotate &Selection...", self)
        ai_annotate_selection.setShortcut(QKeySequence("Ctrl+Shift+A"))
        ai_annotate_selection.triggered.connect(self._ai_annotate_selection)
        ai_menu.addAction(ai_annotate_selection)

        ai_annotate_component = QAction("Annotate &Component...", self)
        ai_annotate_component.triggered.connect(self._ai_annotate_component)
        ai_menu.addAction(ai_annotate_component)

        ai_annotate_rom = QAction("Annotate &Full ROM...", self)
        ai_annotate_rom.triggered.connect(self._ai_annotate_full_rom)
        ai_menu.addAction(ai_annotate_rom)

        ai_menu.addSeparator()

        ai_load_action = QAction("&Load Saved AI Annotations", self)
        ai_load_action.triggered.connect(self._ai_load_annotations)
        ai_menu.addAction(ai_load_action)

        ai_bank_cache_action = QAction("View &Bank Cache Info...", self)
        ai_bank_cache_action.triggered.connect(self._ai_show_bank_cache)
        ai_menu.addAction(ai_bank_cache_action)

        ai_menu.addSeparator()

        ai_config_action = QAction("Configure &Ollama...", self)
        ai_config_action.triggered.connect(self._ai_configure)
        ai_menu.addAction(ai_config_action)

        # Build menu
        build_menu = menubar.addMenu("&Build")

        open_project_action = QAction("&Open Project...", self)
        open_project_action.triggered.connect(self._open_project)
        build_menu.addAction(open_project_action)

        build_menu.addSeparator()

        build_action = QAction("&Build", self)
        build_action.setShortcut(QKeySequence("Ctrl+B"))
        build_action.triggered.connect(self._run_build)
        build_menu.addAction(build_action)

        show_build_action = QAction("Show Build &Output", self)
        show_build_action.triggered.connect(self._show_build_output)
        build_menu.addAction(show_build_action)

        # ROM5 Packer menu
        packer_menu = menubar.addMenu("ROM&5")

        analyze_packing_action = QAction("&Analyze for Packing...", self)
        analyze_packing_action.triggered.connect(self._packer_analyze)
        packer_menu.addAction(analyze_packing_action)

        build_packed_rom_action = QAction("&Build Packed ROM...", self)
        build_packed_rom_action.triggered.connect(self._packer_build)
        packer_menu.addAction(build_packed_rom_action)

        packer_menu.addSeparator()

        export_build_script_action = QAction("Export Build &Script...", self)
        export_build_script_action.triggered.connect(self._packer_export_script)
        packer_menu.addAction(export_build_script_action)

        export_report_action = QAction("Export &Report...", self)
        export_report_action.triggered.connect(self._packer_export_report)
        packer_menu.addAction(export_report_action)

        packer_menu.addSeparator()

        show_packer_action = QAction("Show &Packer Panel", self)
        show_packer_action.setShortcut(QKeySequence("Ctrl+0"))
        show_packer_action.triggered.connect(self._show_packer_panel)
        packer_menu.addAction(show_packer_action)

        # Help menu
        help_menu = menubar.addMenu("&Help")

        about_action = QAction("&About", self)
        about_action.triggered.connect(self._show_about)
        help_menu.addAction(about_action)

    def _setup_statusbar(self):
        """Set up status bar with clickable work item chips."""
        self.statusbar = QStatusBar()
        self.setStatusBar(self.statusbar)

        # Left side: ROM info
        self.status_address = QLabel("No ROM loaded")
        self.statusbar.addWidget(self.status_address)

        # Center: Clickable work item chips
        self.status_chips = StatusChipsWidget()
        self.status_chips.unclassified_clicked.connect(self._on_chip_unclassified)
        self.status_chips.ai_pending_clicked.connect(self._on_chip_ai_pending)
        self.status_chips.errors_clicked.connect(self._on_chip_errors)
        self.status_chips.undocumented_clicked.connect(self._on_chip_undocumented)
        self.statusbar.addWidget(self.status_chips, 1)  # stretch=1 to take available space

        # Right side: Current address and component
        self.status_location = CompactAddressWidget()
        self.statusbar.addPermanentWidget(self.status_location)

        # Legacy labels (kept for compatibility)
        self.status_component = QLabel("")
        self.status_region = QLabel("")
        self.status_offset = QLabel("")

    def load_rom(self, path: Path) -> None:
        """Load a ROM file."""
        try:
            self.rom = RomFile.load(path)
            self._update_ui()
            self.setWindowTitle(f"Rosetta romiigs v{__rosetta_version__} - {path.name}")
            self.status_address.setText(f"Loaded: {self.rom.rom_name}")

            # Check for unknown bank versions
            if self.rom.has_unknown_banks():
                self._show_unknown_bank_notification()
        except Exception as e:
            QMessageBox.critical(self, "Error", f"Failed to load ROM:\n{e}")

    def _show_unknown_bank_notification(self) -> None:
        """Show a non-blocking status indicator when unknown ROM bank
        versions are detected.

        Pre-Phase-10 this was a modal QMessageBox that blocked the UI
        and appeared on EVERY non-catalog ROM load — including during
        batch inspection workflows, fuzzing, test harnesses, and CI
        screenshots.  Users had no way to dismiss-permanently.

        Now: print to the status bar with an "Unknown ROM" label.
        Users who want the full details invoke the explicit "Bank
        Annotation Cache" dialog (already available in the menu) or
        the new "Show ROM Info" action.  Emergency exit for users
        who never want this at all: set romiigs.toml
        [ui] suppress_unknown_rom_notice = true.
        """
        from ..core.rom_file import ROM_CONTRIBUTION_ISSUES

        # Cheap opt-out via QSettings persistence
        settings = QSettings("RosettaToolchain", "RomExplorer")
        if settings.value("suppress_unknown_rom_notice", False, type=bool):
            return

        unknown = self.rom.get_unknown_bank_checksums()
        self.status_address.setText(
            f"⚠ Unknown ROM: {len(unknown)} bank(s) not in catalog "
            f"— report fingerprint metadata at {ROM_CONTRIBUTION_ISSUES}"
        )
        # Also log the details so users investigating can retrieve them
        # from the log file (via File → View Log) instead of the modal.
        logger.info(
            "Unknown ROM bank checksums detected: %s\nFull report:\n%s",
            ", ".join(unknown),
            self.rom.get_bank_order_report(),
        )

    def _update_ui(self):
        """Update all UI elements with current ROM."""
        # Load components from bank definitions (FC, FD, FE, FF)
        if self.rom:
            rom_def = self._def_loader.detect_rom_type(bytes(self.rom.data))
            if rom_def:
                # Get all components from bank definitions
                all_components = self._def_loader.get_all_components(rom_def.rom_id)
                # Convert ComponentDef to Component and add to rom.components
                for comp_def in all_components:
                    # Check if already in rom.components (avoid duplicates)
                    existing_addrs = {c.address for c in self.rom.components}
                    if comp_def.address not in existing_addrs:
                        # Extract bank and offset from 24-bit address
                        bank = (comp_def.address >> 16) & 0xFF
                        offset = comp_def.address & 0xFFFF
                        comp = Component(
                            id=ComponentId.CUSTOM,
                            name=comp_def.name,
                            offset=offset,
                            size=comp_def.size,
                            description=comp_def.description,
                            color=comp_def.color,
                            bank=bank,
                        )
                        self.rom.components.append(comp)
                # Sort by address
                self.rom.components.sort(key=lambda c: c.address)

        self.tree.set_rom(self.rom)
        self.dashboard.set_rom(self.rom)
        self.memory_map.set_rom(self.rom)
        self.validation_panel.set_rom(self.rom)
        self.constraints_panel.set_rom(self.rom)
        self.patch_panel.set_rom(self.rom)
        self.variant_panel.set_rom(self.rom)
        self.bank_layout_editor.set_rom(self.rom)
        # Surface the loaded ROM to the OpenROM-GS / EPROM export panel so
        # its ROM-info display + Export actions enable.  A fresh ROM clears
        # any stale packed layout from a previous ROM's analysis.
        self.openrom_panel.set_rom_file(self.rom)
        self.openrom_panel.set_packed_layout(None)

        # Load MD-based annotations
        self.annotations = self.annotation_loader.load_all_annotations()

        # Set hex view and disasm view data from Bank $FF (default)
        if self.rom and BankId.FF in self.rom.banks:
            self.current_bank = BankId.FF
            bank_ff = self.rom.banks[BankId.FF]
            self.hex_view.set_data(bank_ff.data, bank_ff.address)
            # Add component highlights
            self.hex_view.set_component_highlights(self.rom.components)
            # Set annotations for rich tooltips and entry point markers
            self.hex_view.set_annotations(self.annotations)

            # Setup disassembler with component symbols and MD annotations
            disasm = Disassembler()

            # Add component symbols
            for comp in self.rom.components:
                disasm.set_symbol(comp.address, comp.name)

            # Add entry point symbols from annotations
            for ep in self.annotations.entry_points:
                disasm.set_symbol(ep.address, ep.name)

            # Add inline comments from annotations
            for ann in self.annotations.inline_annotations:
                if ann.label:
                    disasm.set_symbol(ann.address, ann.label)
                if ann.comment:
                    disasm.set_comment(ann.address, ann.comment)

            # Load or create region map
            self._init_region_map()

            # Wire region map into disassembler
            if self.region_map:
                disasm.set_region_map(self.region_map)

            self.disasm_view.set_disassembler(disasm)
            self.disasm_view.set_data(bank_ff.data, bank_ff.address)
            # Set annotations for entry point highlighting
            self.disasm_view.set_annotations(self.annotations)

            # Update entry navigator with ROM reference
            self.entry_navigator.set_rom(self.rom)

            # Update source correlation with ROM data
            self.source_correlation.set_rom_data(bank_ff.data)

            # Set source editor root path if source is available
            from ..core.source_manager import get_source_manager
            source_manager = get_source_manager()
            if source_manager.is_available:
                source_root = source_manager.source_path
                if source_root:
                    self.source_editor.set_source_root(source_root)

            # Wire structure inspector with ROM data
            self.structure_inspector.set_data(bank_ff.data, bank_ff.address)
            if self.region_map:
                self.structure_inspector.set_region_map(self.region_map)
                self.memory_map.set_region_map(self.region_map)
                self.hex_view.set_region_map(self.region_map)
                self.validation_panel.set_region_map(self.region_map)

            # Add rich entry points from JSON annotations to the navigator
            from .widgets.entry_navigator import EntryPoint
            for rep in self.annotations.rich_entry_points:
                # Create an EntryPoint from RichEntryPoint
                calling_conv = rep.convention
                if rep.inputs:
                    inputs_str = ", ".join(f"{k}={v}" for k, v in rep.inputs.items())
                    calling_conv = f"{calling_conv}: {inputs_str}"
                ep = EntryPoint(
                    address=rep.address,
                    name=rep.name,
                    component=rep.component,
                    calling_conv=calling_conv,
                    description=rep.purpose,
                    doc_ref=""
                )
                # Only add if not already present
                if not self.entry_navigator.get_entry_point_at(rep.address):
                    self.entry_navigator.add_entry_point(ep)

            # Enable AI annotation panel
            self.annotation_panel.set_rom_loaded(True)

            # Load any saved bank-level AI annotations (shared across ROMs)
            bank_annotation_count = self._load_bank_annotations()
            if bank_annotation_count > 0:
                self.status_address.setText(
                    f"Loaded {bank_annotation_count} AI annotations from bank cache"
                )

            # Check for resumable annotation sessions
            self._check_for_resumable_sessions()

            # Update visualization widgets
            self._update_visualization_widgets()

            # Update pipeline progress widget
            self._update_pipeline_progress()

            # Update status bar chips
            self._update_status_chips()
        else:
            self.hex_view.set_data(b"", 0)
            self.disasm_view.set_data(b"", 0)
            self.status_chips.update_counts(0, 0, 0, 0)

    @Slot()
    def _open_rom(self):
        """Open ROM file dialog."""
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Open ROM File",
            "",
            "ROM Files (*.bin *.rom);;All Files (*.*)"
        )
        if path:
            self.load_rom(Path(path))

    @Slot()
    def _download_rom(self):
        """Open ROM download dialog."""
        from .widgets.rom_download_dialog import RomDownloadDialog

        dialog = RomDownloadDialog(self)
        dialog.rom_downloaded.connect(lambda path: self.load_rom(Path(path)))
        dialog.exec()

    @Slot()
    def _save_rom(self):
        """Save current ROM."""
        if self.rom and self.rom.path:
            try:
                self.rom.save()
                self.status_address.setText("Saved")
            except Exception as e:
                QMessageBox.critical(self, "Error", f"Failed to save ROM:\n{e}")

    @Slot()
    def _save_rom_as(self):
        """Save ROM with new filename."""
        if not self.rom:
            return

        path, _ = QFileDialog.getSaveFileName(
            self,
            "Save ROM File",
            "",
            "ROM Files (*.bin);;All Files (*.*)"
        )
        if path:
            try:
                self.rom.save(Path(path))
                self.status_address.setText(f"Saved: {path}")
            except Exception as e:
                QMessageBox.critical(self, "Error", f"Failed to save ROM:\n{e}")

    @Slot()
    def _export_disassembly(self):
        """Export disassembly of current bank or component as .asm file."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        if not self.rom.banks or BankId.FF not in self.rom.banks:
            QMessageBox.warning(self, "No Data", "No disassembly data available.")
            return

        # Choose what to export: component or full bank
        from PySide6.QtWidgets import QInputDialog
        choices = ["Full Bank $FF"]
        comp_map: dict[str, Component] = {}
        for comp in self.rom.components:
            label = f"{comp.name} (${comp.address:06X}, {comp.size:,} bytes)"
            choices.append(label)
            comp_map[label] = comp

        selected, ok = QInputDialog.getItem(
            self, "Export Disassembly",
            "Select region to export:", choices, 0, False)
        if not ok:
            return

        # Determine address range
        bank_ff = self.rom.banks[BankId.FF]
        if selected == "Full Bank $FF":
            export_data = bank_ff.data
            base_addr = bank_ff.address
            suggested = "bank_ff.asm"
        else:
            comp = comp_map[selected]
            offset = comp.address - bank_ff.address
            export_data = bank_ff.data[offset:offset + comp.size]
            base_addr = comp.address
            suggested = f"{comp.name.replace(' ', '_').lower()}.asm"

        # Ask for save location
        path, _ = QFileDialog.getSaveFileName(
            self, "Export Disassembly", suggested,
            "Assembly Files (*.asm *.s);;Text Files (*.txt);;All Files (*)")
        if not path:
            return

        # Build a disassembler with all current symbols
        disasm = Disassembler()
        for addr, name in self.disasm_view._disasm.symbols.items():
            disasm.set_symbol(addr, name)
        for addr, comment in self.disasm_view._disasm.comments.items():
            disasm.set_comment(addr, comment)
        if self.region_map:
            disasm.set_region_map(self.region_map)

        # Disassemble
        lines = disasm.disassemble_range(export_data, base_addr)

        # Format and write
        try:
            with open(path, "w", encoding="utf-8") as f:
                f.write(f"; Disassembly of {selected}\n")
                f.write(f"; ROM: {self.rom.rom_name}\n")
                f.write(f"; Range: ${base_addr:06X}-${base_addr + len(export_data):06X}\n")
                f.write(f"; Generated by ROM Explorer\n")
                f.write(";\n\n")

                for line in lines:
                    text = disasm.format_line(line, show_bytes=True)
                    f.write(text + "\n")

            self.status_address.setText(
                f"Exported {len(lines)} lines to {Path(path).name}")
        except Exception as e:
            QMessageBox.critical(
                self, "Export Error",
                f"Failed to export disassembly:\n{e}")

    @Slot()
    def _goto_address(self):
        """Go to address dialog."""
        from PySide6.QtWidgets import QInputDialog
        text, ok = QInputDialog.getText(
            self, "Go to Address",
            "Enter address (hex, e.g., FF0000):"
        )
        if ok and text:
            try:
                # Parse hex address
                addr = int(text.replace("$", "").replace("0x", ""), 16)
                self._on_address_selected(addr)
            except ValueError:
                QMessageBox.warning(self, "Invalid Address", "Please enter a valid hex address")

    @Slot()
    def _compare_roms(self):
        """Compare current ROM with another."""
        from .comparison import RomComparisonDialog

        # Pass current ROM path if loaded
        rom1_path = self.rom.path if self.rom else None

        dialog = RomComparisonDialog(rom1_path, self)
        dialog.exec()

    @Slot()
    def _extract_component(self):
        """Extract a component to file."""
        if not self.rom or not self.rom.components:
            QMessageBox.warning(
                self, "No Components",
                "No ROM loaded or no components detected."
            )
            return

        # Build component selection list
        from PySide6.QtWidgets import QInputDialog
        component_names = [
            f"{c.name} (${c.address:06X}, {c.size:,} bytes)"
            for c in self.rom.components
        ]

        selected, ok = QInputDialog.getItem(
            self, "Extract Component",
            "Select component to extract:",
            component_names, 0, False
        )

        if ok and selected:
            # Find the component
            idx = component_names.index(selected)
            comp = self.rom.components[idx]

            # Ask for save location
            suggested_name = f"{comp.name.replace(' ', '_').lower()}.bin"
            path, _ = QFileDialog.getSaveFileName(
                self, "Save Component",
                suggested_name,
                "Binary Files (*.bin);;All Files (*.*)"
            )

            if path:
                try:
                    # Extract component data
                    data = self.rom.extract_component(comp.id)
                    Path(path).write_bytes(data)
                    QMessageBox.information(
                        self, "Extraction Complete",
                        f"Extracted {comp.name} ({len(data):,} bytes) to:\n{path}"
                    )
                except Exception as e:
                    QMessageBox.critical(
                        self, "Extraction Error",
                        f"Failed to extract component:\n{str(e)}"
                    )

    @Slot()
    def _validate_signatures(self):
        """Validate ROM signatures."""
        if not self.rom:
            QMessageBox.warning(
                self, "No ROM Loaded",
                "Please load a ROM file first."
            )
            return

        from .toolchain import SignatureValidationDialog

        # Get full ROM data (RomFile stores data as bytearray)
        rom_data = bytes(self.rom.data)

        dialog = SignatureValidationDialog(
            rom_data=rom_data,
            rom_name=self.rom.rom_name,
            parent=self
        )
        dialog.exec()

    @Slot()
    def _toggle_region_overlay(self):
        """Toggle region type colour overlay on the memory map."""
        if self.region_map:
            self.memory_map.set_region_map(self.region_map)
        state = self.memory_map.toggle_region_overlay()
        self.status_address.setText(
            f"Region overlay {'ON' if state else 'OFF'}"
        )

    @Slot()
    def _show_about(self):
        """Show about dialog.

        Shortcut list is regenerated from the current QActions so the
        dialog never drifts from the live bindings.
        """
        lines: list[str] = []
        seen: set[str] = set()
        for action in self.findChildren(QAction):
            shortcut = action.shortcut().toString()
            text = action.text().replace("&", "").strip()
            if not shortcut or not text or shortcut in seen:
                continue
            seen.add(shortcut)
            lines.append(f"  {shortcut}: {text}")
        # Present shortcuts sorted lexicographically so the list is
        # stable across runs regardless of widget construction order.
        shortcuts_block = "\n".join(sorted(lines))

        QMessageBox.about(
            self, "About romiigs",
            f"Rosetta romiigs v{__rosetta_version__}\n\n"
            "Apple IIgs ROM archaeology, editing, and validation tool.\n\n"
            "Part of the Rosetta Toolchain.\n\n"
            "Keyboard Shortcuts:\n"
            f"{shortcuts_block}"
        )

    def _set_theme(self, mode: ThemeMode) -> None:
        """Set the application theme."""
        from PySide6.QtWidgets import QApplication
        ThemeManager.instance().set_theme(mode, QApplication.instance())
        self.status_address.setText(f"Theme: {mode.value}")

    @Slot()
    def _toggle_theme(self):
        """Toggle between light and dark themes."""
        from PySide6.QtWidgets import QApplication
        new_mode = ThemeManager.instance().toggle_theme(QApplication.instance())
        self.status_address.setText(f"Theme: {new_mode.value}")

    # ═══════════════════════════════════════════════════════════════
    # Panel minimize/restore handlers
    # ═══════════════════════════════════════════════════════════════

    def _on_left_tab_changed(self, index: int):
        """Handle left panel tab changes - minimize on index 0."""
        if index == 0 and not self._left_panel_collapsed:
            self._toggle_left_panel()

    def _on_center_tab_changed(self, index: int):
        """Handle center panel tab changes - minimize on index 0."""
        if index == 0 and not self._center_panel_collapsed:
            self._toggle_center_panel()

    def _on_right_tab_changed(self, index: int):
        """Handle right panel tab changes - minimize on index 0."""
        if index == 0 and not self._right_panel_collapsed:
            self._toggle_right_panel()

    @Slot()
    def _toggle_left_panel(self):
        """Toggle left panel collapse/expand."""
        sizes = self.main_splitter.sizes()
        if self._left_panel_collapsed:
            # Expand
            sizes[0] = self._left_panel_width
            self.main_splitter.setSizes(sizes)
            self._left_panel_collapsed = False
            self.left_tabs.setCurrentIndex(1)  # Switch to first real tab
            self.left_tabs.tabBar().setTabText(0, "◀")
        else:
            # Collapse
            self._left_panel_width = sizes[0] if sizes[0] > 50 else 220
            sizes[0] = 25  # Just enough for tab bar
            self.main_splitter.setSizes(sizes)
            self._left_panel_collapsed = True
            self.left_tabs.tabBar().setTabText(0, "▶")

    @Slot()
    def _toggle_center_panel(self):
        """Toggle center panel collapse/expand."""
        sizes = self.main_splitter.sizes()
        if self._center_panel_collapsed:
            # Expand
            sizes[1] = self._center_panel_width
            self.main_splitter.setSizes(sizes)
            self._center_panel_collapsed = False
            self.center_tabs.setCurrentIndex(2)  # Switch to Disasm tab
            self.center_tabs.tabBar().setTabText(0, "◀")
        else:
            # Collapse
            self._center_panel_width = sizes[1] if sizes[1] > 50 else 500
            sizes[1] = 25  # Just enough for tab bar
            self.main_splitter.setSizes(sizes)
            self._center_panel_collapsed = True
            self.center_tabs.tabBar().setTabText(0, "▶")

    @Slot()
    def _toggle_right_panel(self):
        """Toggle right panel collapse/expand."""
        sizes = self.main_splitter.sizes()
        if self._right_panel_collapsed:
            # Expand
            sizes[2] = self._right_panel_width
            self.main_splitter.setSizes(sizes)
            self._right_panel_collapsed = False
            self.right_tabs.setCurrentIndex(3)  # Switch to Docs tab
            self.right_tabs.tabBar().setTabText(0, "◀")
        else:
            # Collapse
            self._right_panel_width = sizes[2] if sizes[2] > 50 else 350
            sizes[2] = 25  # Just enough for tab bar
            self.main_splitter.setSizes(sizes)
            self._right_panel_collapsed = True
            self.right_tabs.tabBar().setTabText(0, "▶")

    @Slot(object)
    def _on_component_selected(self, item):
        """Handle component selection from tree."""
        if isinstance(item, Component):
            self.selected_component = item
            self.status_component.setText(f"{item.name}: {item.description}")
            self.status_offset.setText(f"Offset: ${item.offset:04X}")
            # Update annotation panel button text
            self.annotation_panel.set_selection(item.address, item.address + item.size)
        elif hasattr(item, 'bank_id'):  # Bank
            self.selected_component = None
            self.status_component.setText(f"Bank ${item.bank_id.value:02X}")
            self.status_offset.setText(f"Checksum: {item.checksum()}")

    def _get_bank_for_address(self, address: int) -> Optional[BankId]:
        """Determine which bank contains the given address."""
        if not self.rom:
            return None
        for bank_id, bank in self.rom.banks.items():
            if bank.address <= address < bank.address + len(bank.data):
                return bank_id
        return None

    def _switch_to_bank(self, bank_id: BankId) -> bool:
        """Switch hex/disasm views to display the specified bank."""
        if not self.rom or bank_id not in self.rom.banks:
            return False

        if bank_id == self.current_bank:
            return True  # Already on this bank

        bank = self.rom.banks[bank_id]
        self.current_bank = bank_id

        # Update hex view
        self.hex_view.set_data(bank.data, bank.address)
        self.hex_view.set_component_highlights(self.rom.components)
        self.hex_view.set_annotations(self.annotations)
        if self.region_map:
            self.hex_view.set_region_map(self.region_map)

        # Reuse existing disassembler to preserve AI comments and symbols
        # Just update the data pointer - comments/symbols persist across bank switches
        disasm = self.disasm_view._disasm
        if disasm is None:
            disasm = Disassembler()
            self.disasm_view.set_disassembler(disasm)

        # Add component symbols (idempotent - dict update)
        for comp in self.rom.components:
            disasm.set_symbol(comp.address, comp.name)

        # Add entry point symbols from annotations
        if self.annotations:
            for ep in self.annotations.entry_points:
                disasm.set_symbol(ep.address, ep.name)
            for ann in self.annotations.inline_annotations:
                if ann.label:
                    disasm.set_symbol(ann.address, ann.label)
                if ann.comment and ann.address not in disasm.comments:
                    # Only set if not already set (preserve AI comments)
                    disasm.set_comment(ann.address, ann.comment)

        if self.region_map:
            disasm.set_region_map(self.region_map)

        # Just update the data view - disassembler with comments is preserved
        self.disasm_view.set_data(bank.data, bank.address)
        if self.annotations:
            self.disasm_view.set_annotations(self.annotations)

        # Update structure inspector
        self.structure_inspector.set_data(bank.data, bank.address)

        # Rebuild the Call Graph from the newly selected bank's edges.
        self._update_visualization_widgets()

        self.status_address.setText(f"Switched to Bank ${bank_id.value:02X}")
        return True

    @Slot(int)
    def _on_address_selected(self, address: int):
        """Handle address navigation with region-aware view dispatch."""
        # Check if we need to switch banks
        target_bank = self._get_bank_for_address(address)
        if target_bank and target_bank != self.current_bank:
            self._switch_to_bank(target_bank)

        self.hex_view.goto_address(address)
        self.disasm_view.goto_address(address)
        self.memory_map.highlight_address(address)
        self.status_address.setText(f"${address:06X}")

        # Update component info and status bar location
        comp_name = ""
        if self.rom:
            comp = self.rom.get_component_at(address)
            if comp:
                comp_name = comp.name
                self.status_component.setText(f"{comp.name}")

        # Update compact address display in status bar
        self.status_location.set_address(address, comp_name)

        # Region-aware view dispatch and status update
        self._update_status_region(address)
        self._dispatch_view_for_address(address)

    @Slot(int)
    def _on_hex_cursor_moved(self, address: int):
        """Handle cursor movement in hex view."""
        self.status_address.setText(f"${address:06X}")
        self.memory_map.highlight_address(address)

        # Mirror disasm-view navigation.  Previously this slot updated
        # only status bar + memory map; users who navigated in the hex
        # view then flipped to the Disasm tab found the cursor parked
        # at a stale address.  Guard re-entrancy with a flag so the
        # reciprocal update in _on_disasm_cursor_moved doesn't
        # ping-pong.
        if not self._syncing_cursor:
            self._syncing_cursor = True
            try:
                self.disasm_view.goto_address(address)
            finally:
                self._syncing_cursor = False

        # Update component info
        if self.rom:
            comp = self.rom.get_component_at(address)
            if comp:
                self.status_component.setText(f"{comp.name}")
                self.status_offset.setText(f"Offset: ${address - comp.address:04X}")
            else:
                self.status_component.setText("")
                self.status_offset.setText("")

        self._update_status_region(address)

    @Slot(int, int)
    def _on_bytes_modified(self, start_address: int, count: int):
        """Hex-view edits → refresh the disasm view so the decoded
        instructions reflect the new bytes.

        Without this wiring the two views displayed divergent content
        after any edit: hex view showed the new bytes, disasm view kept
        decoding the old bytes from its own cached reference until the
        user switched banks.
        """
        # Push the hex view's current bytes back into the disasm view.
        # set_data re-runs the disassembler from scratch, which is
        # correct and fast on a 64KB bank.
        if self.hex_view._data is not None:
            base = self.hex_view._base_address
            self.disasm_view.set_data(bytes(self.hex_view._data), base)

        # Also refresh the source-correlation panel's hex preview if
        # it's visible — another duplicate hex surface that used to
        # drift after edits.  Push the fresh bytes first, then ask
        # the panel to re-render from them.
        if hasattr(self, "source_correlation") and self.source_correlation is not None:
            if self.hex_view._data is not None:
                self.source_correlation.set_rom_data(bytes(self.hex_view._data))
            if hasattr(self.source_correlation, "refresh_rom_bytes"):
                self.source_correlation.refresh_rom_bytes()

    @Slot(int)
    def _on_disasm_cursor_moved(self, address: int):
        """Handle cursor movement in disasm view."""
        self.status_address.setText(f"${address:06X}")
        self.memory_map.highlight_address(address)
        # Sync hex view (guarded against the reciprocal hex→disasm update).
        if not self._syncing_cursor:
            self._syncing_cursor = True
            try:
                self.hex_view.goto_address(address)
            finally:
                self._syncing_cursor = False

        # Update component info
        if self.rom:
            comp = self.rom.get_component_at(address)
            if comp:
                self.status_component.setText(f"{comp.name}")
                self.status_offset.setText(f"Offset: ${address - comp.address:04X}")
            else:
                self.status_component.setText("")
                self.status_offset.setText("")

        self._update_status_region(address)

    @Slot(int)
    def _on_branch_followed(self, target: int):
        """Handle following a branch/jump in disasm view."""
        self.status_address.setText(f"${target:06X} (branch target)")
        self.memory_map.highlight_address(target)
        self.hex_view.goto_address(target)

    @Slot()
    def _show_hex_search(self):
        """Reveal + focus the hex-view search bar (Ctrl+F in the hex view)."""
        self.hex_search_bar.show_and_focus()

    @Slot()
    def _show_disasm_search(self):
        """Reveal + focus the disasm search bar (Ctrl+F in the disasm view)."""
        self.disasm_search_bar.show_and_focus()

    @Slot(str, int)
    def _on_tool_selected(self, tool_name: str, tool_number: int):
        """Handle tool selection from function browser."""
        self.status_component.setText(f"Tool ${tool_number:02X}: {tool_name}")

    @Slot(str)
    def _on_source_file_opened(self, file_path: str):
        """Handle source file opened from source correlation view."""
        self.status_address.setText(f"Source: {Path(file_path).name}")
        # Also open in source editor
        if hasattr(self, 'source_editor'):
            self.source_editor._open_file(Path(file_path))
            self.center_tabs.setCurrentWidget(self.source_editor)

    @Slot(str)
    def _on_doc_requested(self, doc_ref: str):
        """Handle documentation view request from entry navigator."""
        import subprocess
        import os

        # First, try to find in internal toolbox docs
        if hasattr(self, 'doc_viewer'):
            # Try to find matching internal documentation
            self.doc_viewer.show_doc(doc_ref)
            self.right_tabs.setCurrentWidget(self.doc_viewer)
            self.status_address.setText(f"Documentation: {doc_ref}")
            return

        # Fallback: Use source manager to find documentation
        from ..core.source_manager import get_source_manager
        manager = get_source_manager()
        if manager.is_available:
            doc_base = manager.get_firmware_path()
        else:
            # Use project root docs/source/GSFirmware
            here = Path(__file__).parent
            doc_base = here.parent.parent.parent.parent / "docs" / "annotated" / "GSFirmware"
        doc_path = doc_base / doc_ref if doc_base else Path(doc_ref)

        if not doc_path.exists():
            QMessageBox.warning(
                self, "Documentation Not Found",
                f"Could not find documentation file:\n{doc_path}"
            )
            return

        # Try to open in default viewer (works cross-platform)
        try:
            if os.name == 'nt':  # Windows
                os.startfile(str(doc_path))
            elif os.name == 'posix':  # Linux/Mac
                subprocess.run(['xdg-open', str(doc_path)], check=True)
            self.status_address.setText(f"Opened: {doc_ref}")
        except Exception as e:
            QMessageBox.warning(
                self, "Error Opening Documentation",
                f"Could not open documentation:\n{e}"
            )

    @Slot()
    def _open_project(self):
        """Open a Rosetta project configuration file."""
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Open Project Configuration",
            "",
            "TOML Config (rosetta.toml);;All Files (*)"
        )
        if path:
            try:
                from ..toolchain import RosettaConfig
                config = RosettaConfig.load(Path(path))
                self.build_panel.set_config(config)
                self.status_address.setText(f"Loaded project: {config.project_name}")
                # Switch to build tab
                self.right_tabs.setCurrentWidget(self.build_panel)
            except Exception as e:
                QMessageBox.critical(
                    self, "Project Load Error",
                    f"Failed to load project configuration:\n{str(e)}"
                )

    @Slot()
    def _run_build(self):
        """Run a build using the current project configuration."""
        # Switch to build output tab
        self.right_tabs.setCurrentWidget(self.build_panel)
        # Trigger build
        self.build_panel._on_build()

    @Slot()
    def _show_build_output(self):
        """Show the build output panel."""
        self.right_tabs.setCurrentWidget(self.build_panel)

    @Slot(str, int, int)
    def _on_navigate_to_file(self, file_path: str, line: int, column: int):
        """Handle navigation to a file location from build errors.

        VS Code cold-start can take 1-3 seconds — previously
        subprocess.run(check=True, capture_output=True) blocked the UI
        thread for the full launch duration.  Popen is non-blocking;
        we just fire and forget.  The user sees immediate feedback
        (status-bar message) regardless of whether VS Code is still
        loading.
        """
        import subprocess
        import os

        path = Path(file_path)
        if not path.exists():
            QMessageBox.warning(
                self, "File Not Found",
                f"Could not find file:\n{path}"
            )
            return

        # Try VS Code first (non-blocking).  Popen with `creationflags`
        # on Windows detaches the child so it outlives this GUI.
        code_kwargs: dict = {}
        if os.name == "nt":
            # CREATE_NEW_PROCESS_GROUP | DETACHED_PROCESS
            code_kwargs["creationflags"] = 0x00000200 | 0x00000008
        try:
            subprocess.Popen(
                ["code", "-g", f"{path}:{line}:{column}"],
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                **code_kwargs,
            )
            self.status_address.setText(f"Opened in VS Code: {path.name}:{line}")
            return
        except FileNotFoundError:
            pass  # `code` not on PATH — fall through to OS default handler

        # Fallback: platform default handler.  os.startfile is itself
        # non-blocking on Windows; xdg-open via Popen is non-blocking
        # on POSIX.
        try:
            if os.name == "nt":
                os.startfile(str(path))
            elif os.name == "posix":
                subprocess.Popen(
                    ["xdg-open", str(path)],
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            self.status_address.setText(f"Opened: {path.name}:{line}")
        except Exception as e:
            QMessageBox.warning(
                self, "Error Opening File",
                f"Could not open file:\n{e}"
            )

    # ------------------------------------------------------------------
    # Region map management
    # ------------------------------------------------------------------

    def _init_region_map(self) -> None:
        """Load a saved region map, or create and pre-populate one.

        Priority order:
        1. Persisted map from disk (preserves user overrides)
        2. Fresh map pre-populated from ROM definitions + annotations
        """
        if not self.rom:
            return

        # Try to load a persisted region map first
        saved = self._region_storage.load(self.rom.checksum)
        if saved is not None:
            self.region_map = saved
            count = len(self.region_map.all_regions())
            self.status_address.setText(
                f"Loaded {count} saved regions for {self.rom.rom_name}"
            )
            return

        # No saved map — create and pre-populate from authoritative sources
        self.region_map = RegionMap(self.rom.size)
        added = 0

        # Pre-populate from ROM definitions (JSON)
        rom_def = self._def_loader.detect_rom_type(bytes(self.rom.data))
        if rom_def:
            added += self._region_loader.load_from_rom_definition(
                rom_def, self.region_map
            )
            # Also load per-bank definitions
            for bank_def in self._def_loader.load_banks_for_rom(rom_def.rom_id):
                added += self._region_loader.load_from_bank_definition(
                    bank_def, self.region_map
                )

        # Pre-populate from annotations (MD documentation)
        if self.annotations:
            added += self._region_loader.load_from_annotations(
                self.annotations, self.region_map
            )

        if added > 0:
            self.status_address.setText(
                f"Pre-populated {added} regions from definitions"
            )

    # -- Region type → preferred view tab index -------------------------
    _CODE_TYPES = frozenset({
        RegionType.CODE,
        RegionType.VECTOR,
    })
    _HEX_TYPES = frozenset({
        RegionType.DATA_BYTE,
        RegionType.DATA_WORD,
        RegionType.DATA_LONG,
        RegionType.DATA_DWORD,
        RegionType.FILL,
        RegionType.HEADER,
        RegionType.UNKNOWN,
    })
    # Strings, tables, pointers → disassembly (shows DC.x)
    _DISASM_DATA_TYPES = frozenset({
        RegionType.STRING_ASCII,
        RegionType.STRING_HIGH,
        RegionType.STRING_PASCAL,
        RegionType.STRING_C,
        RegionType.TABLE_JUMP,
        RegionType.TABLE_DISPATCH,
        RegionType.TABLE_DATA,
        RegionType.POINTER,
        RegionType.POINTER_TABLE,
    })

    def _dispatch_view_for_address(self, address: int) -> None:
        """Switch to the most appropriate view tab for *address*."""
        if not self.region_map:
            return

        region = self.region_map.get_region_at(address)
        if region is None:
            return  # no region info — don't change the current tab

        rtype = region.region_type

        if rtype == RegionType.STRUCTURE:
            # Show structure inspector in the context tabs
            struct_name = region.metadata.get("structure_name")
            self.structure_inspector.inspect_address(address, struct_name)
            self.right_tabs.setCurrentWidget(self.structure_inspector)
            # Also show hex view for the raw bytes
            self.center_tabs.setCurrentIndex(1)  # Hex
        elif rtype in self._CODE_TYPES or rtype in self._DISASM_DATA_TYPES:
            self.center_tabs.setCurrentIndex(2)  # Disassembly
        elif rtype in self._HEX_TYPES:
            self.center_tabs.setCurrentIndex(1)  # Hex

    def _update_status_region(self, address: int) -> None:
        """Update the region label in the status bar."""
        if not self.region_map:
            self.status_region.setText("")
            return

        region = self.region_map.get_region_at(address)
        if region is None:
            self.status_region.setText("")
            return

        parts = [region.region_type.name]
        if region.label:
            parts.insert(0, region.label)
        parts.append(f"({region.source.name})")
        self.status_region.setText(" | ".join(parts))

    @Slot()
    def _detect_regions(self) -> None:
        """Run the auto-detection engine on the current ROM.

        Detection iterates four banks with multiple detectors each
        (fill, string, code, table, pointer, vector).  On Mark Twain
        or any 256KB ROM this is long enough that running synchronously
        on the UI thread was freezing the whole window.  We move the
        work to a QThread and surface progress via the status bar.
        """
        if not self.rom:
            QMessageBox.warning(
                self, "No ROM Loaded",
                "Please load a ROM file first."
            )
            return

        if self.region_map is None:
            self.region_map = RegionMap(self.rom.size)

        # Clear previous auto-detected regions, keep authoritative sources
        self.region_map.clear_source(RegionSource.AUTO_DETECTED)

        self.status_address.setText("Detecting regions...")

        # Kick off the worker; keep a reference so Qt doesn't GC it.
        self._detect_worker = _DetectRegionsWorker(self.rom, self.region_map)
        self._detect_worker.completed.connect(self._on_detect_regions_completed)
        self._detect_worker.progress.connect(self._on_detect_regions_progress)
        self._detect_worker.finished.connect(self._detect_worker.deleteLater)
        self._detect_worker.start()

    @Slot(str)
    def _on_detect_regions_progress(self, message: str) -> None:
        self.status_address.setText(message)

    @Slot()
    def _on_detect_regions_completed(self) -> None:
        """Detection worker finished; apply region_map to all widgets."""
        count = len(self.region_map.all_regions())
        stats = self.region_map.get_coverage_stats()
        classified = sum(v for k, v in stats.items() if k != RegionType.UNKNOWN)
        total = self.rom.size if self.rom else 0
        pct = (classified / total * 100) if total else 0

        self.status_address.setText(
            f"Detected {count} regions ({pct:.0f}% classified)"
        )

        # Wire updated region map into the disassembler
        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if disasm:
                disasm.set_region_map(self.region_map)
                self.disasm_view.viewport().update()

        # Update visualization widgets
        self.memory_map.set_region_map(self.region_map)
        self.structure_inspector.set_region_map(self.region_map)
        self.hex_view.set_region_map(self.region_map)

        # Update pipeline progress
        self._update_pipeline_progress()

    @Slot()
    def _save_region_map(self) -> None:
        """Save the current region map to disk."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "No ROM is loaded.")
            return

        if not self.region_map:
            QMessageBox.warning(self, "No Region Map", "No region map to save.")
            return

        path = self._region_storage.save(
            self.rom.checksum,
            self.region_map,
            rom_name=self.rom.rom_name,
            rom_size=self.rom.size,
        )
        count = len(self.region_map.all_regions())
        self.status_address.setText(f"Saved {count} regions to {path.name}")

    @Slot()
    def _load_region_map(self) -> None:
        """Load a previously saved region map from disk."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "No ROM is loaded.")
            return

        loaded = self._region_storage.load(self.rom.checksum)
        if loaded is None:
            QMessageBox.information(
                self, "No Saved Map",
                f"No saved region map found for {self.rom.rom_name}."
            )
            return

        self.region_map = loaded
        count = len(self.region_map.all_regions())
        self.status_address.setText(f"Loaded {count} regions")

        # Wire into disassembler and all region-aware widgets
        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if disasm:
                disasm.set_region_map(self.region_map)
        self._refresh_region_widgets()

    def _on_region_classified(self, start: int, end: int,
                              type_name: str, label: str) -> None:
        """Handle user region classification from context menu.

        Args:
            start: Start address (inclusive).
            end: End address (exclusive).
            type_name: RegionType name, "CLEAR" to remove, or "LABEL" to set label.
            label: Optional label for the region.
        """
        if self.region_map is None:
            if not self.rom:
                return
            self.region_map = RegionMap(self.rom.size)

        if type_name == "CLEAR":
            # Remove any USER_OVERRIDE region at this address
            existing = self.region_map.get_region_at(start)
            if existing and existing.source == RegionSource.USER_OVERRIDE:
                self.region_map.remove_region(existing)
                self.status_address.setText(
                    f"Cleared user override at ${start:06X}")
            self._refresh_region_widgets()
            return

        if type_name == "LABEL":
            # Set label on existing region at this address
            existing = self.region_map.get_region_at(start)
            if existing:
                existing.label = label
                self.status_address.setText(
                    f"Labelled ${start:06X}: {label}")
            return

        # Create a USER_OVERRIDE region
        try:
            region_type = RegionType[type_name]
        except KeyError:
            return

        region = Region(
            start=start,
            end=end,
            region_type=region_type,
            source=RegionSource.USER_OVERRIDE,
            label=label,
        )
        self.region_map.add_region(region, allow_overlap=True)
        self.status_address.setText(
            f"Marked ${start:06X}-${end:06X} as {region_type.name}")
        self._refresh_region_widgets()

    def _refresh_region_widgets(self) -> None:
        """Refresh all region-aware widgets after a region map change."""
        if hasattr(self, 'disasm_view') and self.disasm_view:
            self.disasm_view.viewport().update()
        if self.region_map is not None:
            if hasattr(self, 'hex_view') and self.hex_view:
                self.hex_view.set_region_map(self.region_map)
            if hasattr(self, 'memory_map'):
                self.memory_map.set_region_map(self.region_map)

    @Slot()
    def _load_listing_file(self) -> None:
        """Load a .lst file to seed region map with code symbols."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "No ROM is loaded.")
            return

        path, _ = QFileDialog.getOpenFileName(
            self, "Load Listing File", "",
            "Listing Files (*.lst *.list);;All Files (*)")
        if not path:
            return

        from ..core.lst_parser import parse_listing_file

        try:
            result = parse_listing_file(path)
        except Exception as e:
            QMessageBox.critical(
                self, "Parse Error",
                f"Failed to parse listing file:\n{e}")
            return

        if not result.symbols:
            QMessageBox.information(
                self, "No Symbols",
                "No symbols found in the listing file.")
            return

        if self.region_map is None:
            self.region_map = RegionMap(self.rom.size)

        # Determine base address from current bank
        base_address = 0xFF0000
        if self.rom and BankId.FF in self.rom.banks:
            base_address = self.rom.banks[BankId.FF].address

        added = self._region_loader.load_from_listing(
            result, base_address, self.region_map)

        # Also add symbols to the disassembler
        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if disasm:
                for addr, label in result.symbols.items():
                    absolute = (base_address + addr
                                if addr < base_address else addr)
                    disasm.set_symbol(absolute, label)

        self.status_address.setText(
            f"Loaded {added} symbols from listing "
            f"({len(result.symbols)} total)")
        self._refresh_region_widgets()

    # -------------------------------------------------------------------------
    # AI Annotation Methods
    # -------------------------------------------------------------------------

    @Slot()
    def _ai_annotate_selection(self) -> None:
        """Annotate the currently selected component using AI."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        if not self.selected_component:
            QMessageBox.warning(
                self, "No Component Selected",
                "Please select a component from the tree or memory map first."
            )
            return

        comp = self.selected_component
        self._start_ai_annotation(comp.address, comp.address + comp.size, comp.name)

    @Slot()
    def _ai_annotate_component(self) -> None:
        """Annotate a full component using AI."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        # Build component list
        components = list(self.rom.components) if self.rom.components else []
        if not components:
            QMessageBox.warning(
                self, "No Components",
                "No components defined for this ROM."
            )
            return

        from PySide6.QtWidgets import QInputDialog
        names = [f"{c.name} (${c.address:06X}, {c.size:,} bytes)" for c in components]
        selected, ok = QInputDialog.getItem(
            self, "Select Component",
            "Choose a component to annotate:", names, 0, False
        )
        if not ok:
            return

        idx = names.index(selected)
        comp = components[idx]
        self._start_ai_annotation(comp.address, comp.address + comp.size, comp.name)

    @Slot()
    def _ai_annotate_full_rom(self) -> None:
        """Annotate all code regions in the ROM using AI.

        This annotates each bank sequentially (FC, FD, FE, FF) since
        the annotation engine works on one bank at a time.
        """
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        # Get available banks in order
        bank_order = [BankId.FC, BankId.FD, BankId.FE, BankId.FF]
        available_banks = [b for b in bank_order if b in self.rom.banks]

        if not available_banks:
            QMessageBox.warning(
                self, "No Banks",
                "No ROM banks found to annotate."
            )
            return

        bank_names = ", ".join(f"${b.value:02X}" for b in available_banks)
        reply = QMessageBox.question(
            self, "Annotate Full ROM",
            f"This will annotate all {len(available_banks)} ROM banks:\n"
            f"{bank_names}\n\n"
            "Each bank will be annotated sequentially.\n"
            "This may take several minutes.\n\n"
            "Continue?",
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No
        )
        if reply != QMessageBox.StandardButton.Yes:
            return

        # Store bank queue for sequential processing
        self._pending_bank_annotations = list(available_banks)
        self._full_rom_annotation_active = True
        self._full_rom_bank_list = [b.value for b in available_banks]  # Track all banks
        self._current_annotating_bank = None  # Track current bank

        # Show bank progress panel
        self.annotation_panel.show_bank_progress(self._full_rom_bank_list)

        self._annotate_next_bank()

    def _annotate_next_bank(self) -> None:
        """Annotate the next bank in the queue for full ROM annotation."""
        if not hasattr(self, '_pending_bank_annotations') or not self._pending_bank_annotations:
            # All banks done
            self._full_rom_annotation_active = False
            self._current_annotating_bank = None
            self.statusBar().showMessage("Full ROM annotation complete", 5000)
            return

        bank_id = self._pending_bank_annotations.pop(0)
        bank = self.rom.banks.get(bank_id)
        if not bank:
            # Skip missing bank, mark as skipped, try next
            from .widgets.annotation_panel import BankStatus
            self.annotation_panel.set_bank_status(bank_id.value, BankStatus.SKIPPED)
            self._annotate_next_bank()
            return

        # Track current bank and mark as in progress
        self._current_annotating_bank = bank_id.value
        self._last_bank_annotation_count = 0  # Reset for new bank
        from .widgets.annotation_panel import BankStatus
        self.annotation_panel.set_bank_status(bank_id.value, BankStatus.IN_PROGRESS)

        remaining = len(self._pending_bank_annotations)
        self.statusBar().showMessage(
            f"Annotating Bank ${bank_id.value:02X}... ({remaining} banks remaining)"
        )

        # Annotate this bank's full range
        start_addr = bank.address
        end_addr = bank.address + len(bank.data)
        self._start_ai_annotation(start_addr, end_addr, f"Bank ${bank_id.value:02X}")

    @Slot()
    def _ai_load_annotations(self) -> None:
        """Load previously saved AI annotations."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        from ..core.ai_annotation_storage import AnnotationStore
        store = AnnotationStore()

        if not store.has_saved(self.rom.checksum):
            QMessageBox.information(
                self, "No Saved Annotations",
                f"No saved AI annotations found for this ROM."
            )
            return

        annotation_set = store.load(self.rom.checksum)
        if annotation_set is None:
            return

        # Apply to disassembler
        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if disasm:
                count = 0
                # Load annotations
                for addr, comment in annotation_set.annotations.items():
                    disasm.set_comment(addr, comment, source="ai")
                    count += 1

                # Load section headers
                section_count = 0
                for addr, header in annotation_set.section_headers.items():
                    disasm.set_section_header(addr, header)
                    section_count += 1

                # Load file headers (keys are address ranges like "FF0000-FF0100")
                file_count = 0
                for key, header in annotation_set.file_headers.items():
                    # Parse start address from range key (e.g., "FF0000-FF0100" -> 0xFF0000)
                    try:
                        start_addr_str = key.split("-")[0]
                        addr = int(start_addr_str, 16)
                        disasm.set_file_header(addr, header)
                        file_count += 1
                    except (ValueError, IndexError):
                        pass  # Skip malformed keys

                # Refresh cached lines to show new comments
                self.disasm_view.refresh_comments()

                # Status message
                parts = [f"{count} annotations"]
                if section_count > 0:
                    parts.append(f"{section_count} section headers")
                if file_count > 0:
                    parts.append(f"{file_count} file headers")
                self.status_address.setText(f"Loaded {', '.join(parts)}")

                # Update pipeline progress to reflect loaded annotations
                self._update_pipeline_progress()

    @Slot()
    def _ai_configure(self) -> None:
        """Configure Ollama connection settings."""
        from .widgets.annotation_panel import OllamaConfigDialog
        dialog = OllamaConfigDialog(self)
        dialog.set_config(self.annotation_panel.get_config())

        if dialog.exec() == QDialog.DialogCode.Accepted:
            config = dialog.get_config()
            # Store config for future use
            self._ai_config = config

    @Slot()
    def _ai_show_bank_cache(self) -> None:
        """Show information about cached bank annotations."""
        from ..core.ai_annotation_storage import AnnotationStore
        store = AnnotationStore()

        bank_list = store.list_bank_annotations()

        if not bank_list:
            QMessageBox.information(
                self, "Bank Cache",
                "No cached bank annotations found.\n\n"
                "Bank annotations are created when you run AI annotation "
                "and are automatically reused across ROMs with identical banks."
            )
            return

        # Build info table
        lines = ["AI Annotation Bank Cache\n"]
        lines.append("=" * 70)
        lines.append(f"{'Bank':<8} {'Annotations':>12} {'Model':<25} {'Modified':<20}")
        lines.append("-" * 70)

        for info in bank_list:
            bank_id = info.get("bank_id", 0)
            count = info.get("annotation_count", 0)
            model = info.get("model_used", "unknown")[:24]
            modified = info.get("modified", "")[:19]  # Trim to date+time

            lines.append(f"${bank_id:02X}      {count:>12,} {model:<25} {modified}")

        lines.append("-" * 70)
        lines.append(f"Total: {len(bank_list)} banks cached")

        # Show current ROM's bank checksums if loaded
        if self.rom:
            lines.append("\n\nCurrent ROM Bank Checksums:")
            lines.append("-" * 40)
            for bank_id, bank in sorted(self.rom.banks.items(), key=lambda x: x[0].value):
                checksum = bank.checksum()
                # Check if this bank has cached annotations
                has_cache = store.has_bank_saved(checksum)
                cache_status = " [cached]" if has_cache else ""
                lines.append(f"  Bank ${bank_id.value:02X}: {checksum}{cache_status}")

        # Show in a dialog with scrollable text
        from PySide6.QtWidgets import QTextEdit
        dialog = QDialog(self)
        dialog.setWindowTitle("Bank Annotation Cache")
        dialog.resize(600, 400)

        layout = QVBoxLayout(dialog)
        text_edit = QTextEdit()
        text_edit.setReadOnly(True)
        text_edit.setFontFamily("Consolas")
        text_edit.setText("\n".join(lines))
        layout.addWidget(text_edit)

        from PySide6.QtWidgets import QDialogButtonBox
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok)
        buttons.accepted.connect(dialog.accept)
        layout.addWidget(buttons)

        dialog.exec()

    def _start_ai_annotation(
        self, start: int, end: int, component_name: str = ""
    ) -> None:
        """Start AI annotation for a range."""
        if not self.rom:
            return

        # Get config
        config = getattr(self, '_ai_config', None) or self.annotation_panel.get_config()

        # Get bank data and check for existing annotations
        bank_data = None
        base_address = 0
        target_bank = None
        target_bank_id = None
        for bank_id, bank in self.rom.banks.items():
            if bank.address <= start < bank.address + len(bank.data):
                bank_data = bank.data
                base_address = bank.address
                target_bank = bank
                target_bank_id = bank_id
                break

        if bank_data is None:
            QMessageBox.warning(
                self, "Invalid Range",
                f"Address ${start:06X} not found in any ROM bank."
            )
            return

        # Check for existing bank annotations
        from ..core.ai_annotation_storage import AnnotationStore
        store = AnnotationStore()
        bank_checksum = target_bank.checksum()
        existing_count = store.get_bank_annotation_count(bank_checksum)

        skip_annotated = False  # If True, skip addresses that already have annotations

        if existing_count > 0:
            # Get info about existing annotations
            bank_info = next(
                (b for b in store.list_bank_annotations()
                 if b["bank_checksum"] == bank_checksum),
                {}
            )
            prev_model = bank_info.get("model_used", "unknown")
            current_model = config.get("model", "gemini-3-flash-preview:cloud")

            # Ask user how to handle existing annotations
            msg = QMessageBox(self)
            msg.setIcon(QMessageBox.Icon.Question)
            msg.setWindowTitle("Existing Annotations Found")
            msg.setText(
                f"Bank ${target_bank_id.value:02X} already has {existing_count} "
                f"AI annotations cached.\n\n"
                f"How would you like to proceed?"
            )

            # Show model info to help with upgrade decisions
            model_info = f"Previous model: {prev_model}\nCurrent model: {current_model}\n\n"
            msg.setInformativeText(
                model_info +
                "• Overwrite: Re-annotate with current model (recommended for model upgrades)\n"
                "• Update: Keep existing, only annotate unannotated addresses\n"
                "• Cancel: Don't run annotation"
            )

            overwrite_btn = msg.addButton("Overwrite", QMessageBox.ButtonRole.DestructiveRole)
            update_btn = msg.addButton("Update", QMessageBox.ButtonRole.AcceptRole)
            cancel_btn = msg.addButton("Cancel", QMessageBox.ButtonRole.RejectRole)

            # Default to Overwrite if model changed, otherwise Update
            if prev_model != current_model:
                msg.setDefaultButton(overwrite_btn)
            else:
                msg.setDefaultButton(update_btn)

            msg.exec()
            clicked = msg.clickedButton()

            if clicked == cancel_btn:
                return
            elif clicked == update_btn:
                skip_annotated = True
                # Load existing annotations into disassembler so engine knows what's done
                existing = store.load_bank(bank_checksum, base_address)
                if existing and hasattr(self, 'disasm_view') and self.disasm_view._disasm:
                    for addr, comment in existing.items():
                        self.disasm_view._disasm.set_comment(addr, comment, source="ai")
            # else: overwrite - proceed without loading existing

        # Create engine
        from ..core.ai_annotation import AnnotationEngine

        # Get or build XRef database for call graph context
        xref_db = getattr(self, '_xref_db', None)

        engine = AnnotationEngine(
            ollama_host=config.get("host", "http://localhost:11434"),
            rom_data=bank_data,
            base_address=base_address,
            disassembler=self.disasm_view._disasm if self.disasm_view else Disassembler(),
            region_map=self.region_map,
            annotations=self.annotations,
            rom_checksum=self.rom.checksum,
            model=config.get("model", "gemini-3-flash-preview:cloud"),
            api_key=config.get("api_key"),
            xref_db=xref_db,
            min_confidence=config.get("min_confidence", 0.5),
            low_confidence_threshold=config.get("low_confidence_threshold", 0.7),
            skip_existing=skip_annotated,  # Skip addresses with existing annotations
        )

        # Set on panel and start
        self.annotation_panel.set_engine(engine)
        self.annotation_panel.set_selection(start, end)
        self.right_tabs.setCurrentWidget(self.annotation_panel)

        # Wire up feedback store for learning from user reviews
        from ..core.ai_context_enhancer import UserFeedbackStore
        feedback_store = UserFeedbackStore()
        self.annotation_panel.set_feedback_store(feedback_store, self.rom.checksum)

        # Trigger annotation
        self.annotation_panel._start_annotation(start, end, component_name)

    def _get_current_selection(self) -> tuple[int, int]:
        """Get the current selection range from selected component."""
        # Use selected component from tree/memory map
        if self.selected_component:
            comp = self.selected_component
            return (comp.address, comp.address + comp.size)

        return (0, 0)

    @Slot(int, int)
    def _ai_annotate_range(self, start: int, end: int) -> None:
        """Annotate a specific address range (from disasm view context menu)."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        if start >= end:
            QMessageBox.warning(
                self, "Invalid Range",
                "Invalid address range for annotation."
            )
            return

        self._start_ai_annotation(start, end)

    @Slot(dict)
    def _on_ai_annotations_applied(self, annotations: dict) -> None:
        """Handle AI annotations being accepted."""
        # Track annotation count for bank progress display
        self._last_bank_annotation_count = len(annotations) if annotations else 0

        if not annotations:
            return

        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if disasm:
                for addr, comment in annotations.items():
                    disasm.set_comment(addr, comment, source="ai")

                # Refresh the cached lines to show new comments
                self.disasm_view.refresh_comments()

                # Force viewport update to ensure display is current
                self.disasm_view.viewport().update()

                self.status_address.setText(
                    f"Applied {len(annotations)} AI annotations"
                )

        # Also save to bank-level storage for reuse across ROMs
        self._save_annotations_to_banks(annotations)

        # Also save to ROM-level annotation storage for persistence
        self._save_ai_annotations_to_storage(annotations)

    @Slot(bool)
    def _on_ai_review_completed(self, was_accepted: bool) -> None:
        """Handle AI review dialog being closed.

        This is called after the review dialog closes, regardless of whether
        the user accepted or rejected annotations. Used to continue full ROM
        annotation to the next bank.
        """
        if not getattr(self, '_full_rom_annotation_active', False):
            return

        # Mark current bank as complete (or error if not accepted)
        current_bank = getattr(self, '_current_annotating_bank', None)
        if current_bank is not None:
            from .widgets.annotation_panel import BankStatus
            annotation_count = getattr(self, '_last_bank_annotation_count', 0)
            if was_accepted:
                self.annotation_panel.mark_bank_complete(current_bank, annotation_count)
            else:
                # Still mark complete even if rejected - we processed it
                self.annotation_panel.mark_bank_complete(current_bank, 0)

        if hasattr(self, '_pending_bank_annotations') and self._pending_bank_annotations:
            # Continue to next bank
            from PySide6.QtCore import QTimer
            QTimer.singleShot(500, self._annotate_next_bank)
        else:
            # All banks done
            self._full_rom_annotation_active = False
            self._current_annotating_bank = None
            QMessageBox.information(
                self, "Full ROM Annotation Complete",
                "All ROM banks have been annotated.\n\n"
                "Use 'Load Saved AI Annotations' to reload them after restarting."
            )

    @Slot(int, str)
    def _on_ai_section_header_applied(self, addr: int, header: str) -> None:
        """Handle AI section header being accepted."""
        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if disasm:
                disasm.set_section_header(addr, header)
                # Section headers need full refresh since they affect layout
                self.disasm_view.refresh_comments()
                self.disasm_view.viewport().update()

    @Slot(dict)
    def _on_ai_section_headers_applied(self, headers: dict) -> None:
        """Handle bulk AI section headers being accepted (from Accept All)."""
        if not headers:
            return

        # Store for later saving to ROM storage
        if not hasattr(self, '_pending_section_headers'):
            self._pending_section_headers = {}
        self._pending_section_headers.update(headers)

        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if disasm:
                for addr, header in headers.items():
                    disasm.set_section_header(addr, header)

                # Section headers need full refresh since they affect layout
                self.disasm_view.refresh_comments()
                self.disasm_view.viewport().update()

                self.status_address.setText(
                    f"Applied {len(headers)} section headers"
                )

        # Also save section headers to ROM storage
        self._save_section_headers_to_storage(headers)

    @Slot(list)
    def _on_ai_file_headers_applied(self, headers: list) -> None:
        """Handle bulk AI file headers being accepted (from Accept All).

        File headers are metadata/documentation for components. They're stored
        for export/documentation purposes but don't display in the disasm view.
        """
        if not headers:
            return

        # Store file headers for later use (export, documentation)
        self._ai_file_headers.extend(headers)
        self.status_address.setText(
            f"Stored {len(headers)} file headers"
        )

    @Slot(object)
    def _on_validation_finished(self, result) -> None:
        """Handle validation completion - update pipeline progress."""
        self._update_pipeline_progress()

    def _save_annotations_to_banks(self, annotations: dict[int, str]) -> None:
        """Save annotations to bank-level storage for reuse across ROMs.

        Groups annotations by which bank they belong to and saves each group
        with the bank's checksum, using relative offsets. Tracks the model
        used and timestamp for future reference.
        """
        if not self.rom:
            return

        from ..core.ai_annotation_storage import AnnotationStore
        store = AnnotationStore()

        # Get current model name for provenance tracking
        config = getattr(self, '_ai_config', None) or self.annotation_panel.get_config()
        model_used = config.get("model", "unknown")

        # Group annotations by bank
        bank_annotations: dict[int, dict[int, str]] = {}  # bank_id -> {addr: comment}

        for addr, comment in annotations.items():
            # Find which bank contains this address
            for bank_id, bank in self.rom.banks.items():
                if bank.address <= addr < bank.address + len(bank.data):
                    bank_num = bank_id.value
                    if bank_num not in bank_annotations:
                        bank_annotations[bank_num] = {}
                    bank_annotations[bank_num][addr] = comment
                    break

        # Save each bank's annotations with model info
        for bank_id_val, bank_annots in bank_annotations.items():
            from ..core.rom_file import BankId
            try:
                bank_id = BankId(bank_id_val)
            except ValueError:
                continue

            if bank_id not in self.rom.banks:
                continue

            bank = self.rom.banks[bank_id]
            bank_checksum = bank.checksum()

            store.save_bank(
                bank_checksum=bank_checksum,
                bank_id=bank_id_val,
                base_address=bank.address,
                annotations=bank_annots,
                model_used=model_used,
            )

    def _save_section_headers_to_storage(self, headers: dict[int, str]) -> None:
        """Save section headers to ROM-level storage."""
        if not self.rom or not headers:
            return

        from ..core.ai_annotation_storage import AnnotationStore, StoredAnnotationSet
        store = AnnotationStore()

        existing = store.load(self.rom.checksum)
        if existing:
            # Merge new headers with existing
            merged_headers = dict(existing.section_headers)
            merged_headers.update(headers)

            annotation_set = StoredAnnotationSet(
                rom_checksum=self.rom.checksum,
                annotations=existing.annotations,
                section_headers=merged_headers,
                file_headers=existing.file_headers,
                model_used=existing.model_used,
                total_tokens=existing.total_tokens,
            )
            store.save(self.rom.checksum, annotation_set)

    def _save_ai_annotations_to_storage(self, annotations: dict[int, str]) -> None:
        """Save annotations to ROM-level storage for later loading.

        This enables 'Load Saved AI Annotations' to restore accepted annotations.
        Merges with existing saved annotations if any.
        """
        if not self.rom or not annotations:
            return

        from ..core.ai_annotation_storage import AnnotationStore, StoredAnnotationSet
        store = AnnotationStore()

        # Load existing or create new
        existing = store.load(self.rom.checksum)
        if existing:
            # Merge new annotations with existing
            merged = dict(existing.annotations)
            merged.update(annotations)

            # Also merge section headers if we have them
            section_headers = dict(existing.section_headers)
            if hasattr(self, '_pending_section_headers'):
                section_headers.update(self._pending_section_headers)

            annotation_set = StoredAnnotationSet(
                rom_checksum=self.rom.checksum,
                annotations=merged,
                section_headers=section_headers,
                file_headers=existing.file_headers,
                model_used=existing.model_used,
                total_tokens=existing.total_tokens,
            )
        else:
            config = getattr(self, '_ai_config', None) or self.annotation_panel.get_config()
            annotation_set = StoredAnnotationSet(
                rom_checksum=self.rom.checksum,
                annotations=annotations,
                section_headers=getattr(self, '_pending_section_headers', {}),
                model_used=config.get("model", "unknown"),
            )

        store.save(self.rom.checksum, annotation_set)

    def _load_bank_annotations(self) -> int:
        """Load annotations from bank-level storage for all banks.

        Checks each bank's checksum against saved bank annotations and
        loads any matching annotations.

        Returns:
            Number of annotations loaded.
        """
        if not self.rom:
            return 0

        from ..core.ai_annotation_storage import AnnotationStore
        store = AnnotationStore()

        total_loaded = 0

        if hasattr(self, 'disasm_view') and self.disasm_view:
            disasm = self.disasm_view._disasm
            if not disasm:
                return 0

            for bank_id, bank in self.rom.banks.items():
                bank_checksum = bank.checksum()

                if store.has_bank_saved(bank_checksum):
                    # Load annotations translated to absolute addresses
                    annotations = store.load_bank(bank_checksum, bank.address)
                    if annotations:
                        for addr, comment in annotations.items():
                            disasm.set_comment(addr, comment, source="ai")
                            total_loaded += 1

                    # Load section headers
                    headers = store.load_bank_headers(bank_checksum, bank.address)
                    if headers:
                        for addr, header in headers.items():
                            disasm.set_section_header(addr, header)

            if total_loaded > 0:
                self.disasm_view.refresh_comments()

        return total_loaded

    def _check_for_resumable_sessions(self) -> None:
        """Check for and prompt about resumable annotation sessions."""
        if not self.rom:
            return

        try:
            from ..core.ai_annotation_storage import AnnotationStore
            store = AnnotationStore()
            checkpoints = store.list_checkpoints(self.rom.checksum)

            # Filter to only resumable (in_progress or paused)
            resumable = [
                cp for cp in checkpoints
                if cp.get("status") in ("in_progress", "paused")
            ]

            if not resumable:
                return

            # Build info message
            cp = resumable[0]  # Most recent
            progress = cp.get("progress_percent", 0)
            completed = cp.get("completed_chunks", 0)
            total = cp.get("total_chunks", 0)

            msg = (
                f"Found interrupted annotation session:\n\n"
                f"  Range: ${cp.get('start_address', 0):06X} - ${cp.get('end_address', 0):06X}\n"
                f"  Progress: {completed}/{total} chunks ({progress:.0f}%)\n"
                f"  Status: {cp.get('status', 'unknown')}\n\n"
                f"Would you like to resume this session?"
            )

            reply = QMessageBox.question(
                self,
                "Resume Annotation Session",
                msg,
                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
            )

            if reply == QMessageBox.StandardButton.Yes:
                # Trigger resume by creating engine and starting with session ID
                self._resume_annotation_session(cp["session_id"])

        except Exception as e:
            # Don't block ROM loading on checkpoint errors
            import logging
            logging.getLogger(__name__).warning(
                f"Failed to check for resumable sessions: {e}"
            )

    def _resume_annotation_session(self, session_id: str) -> None:
        """Resume an interrupted annotation session."""
        if not self.rom:
            return

        try:
            from ..core.ai_annotation_storage import AnnotationStore
            store = AnnotationStore()
            checkpoint = store.load_checkpoint(session_id)

            if not checkpoint:
                QMessageBox.warning(
                    self, "Session Not Found",
                    f"Could not find session {session_id}"
                )
                return

            # Get the config
            config = getattr(self, '_ai_config', None) or self.annotation_panel.get_config()

            # Find the appropriate bank
            start = checkpoint.start_address
            bank_data = None
            base_address = 0
            for bank_id, bank in self.rom.banks.items():
                if bank.address <= start < bank.address + len(bank.data):
                    bank_data = bank.data
                    base_address = bank.address
                    break

            if bank_data is None:
                QMessageBox.warning(
                    self, "Invalid Session",
                    f"Session references address ${start:06X} not in ROM."
                )
                return

            # Create engine
            from ..core.ai_annotation import AnnotationEngine
            from ..core.disasm import Disassembler

            xref_db = getattr(self, '_xref_db', None)

            engine = AnnotationEngine(
                ollama_host=config.get("host", "http://localhost:11434"),
                rom_data=bank_data,
                base_address=base_address,
                disassembler=self.disasm_view._disasm if self.disasm_view else Disassembler(),
                region_map=self.region_map,
                annotations=self.annotations,
                rom_checksum=self.rom.checksum,
                model=config.get("model", "gemini-3-flash-preview:cloud"),
                api_key=config.get("api_key"),
                xref_db=xref_db,
                min_confidence=config.get("min_confidence", 0.5),
                low_confidence_threshold=config.get("low_confidence_threshold", 0.7),
            )

            # Set up panel
            self.annotation_panel.set_engine(engine)
            self.annotation_panel.set_selection(
                checkpoint.start_address, checkpoint.end_address
            )
            self.right_tabs.setCurrentWidget(self.annotation_panel)

            # Set up feedback store
            from ..core.ai_context_enhancer import UserFeedbackStore
            feedback_store = UserFeedbackStore()
            self.annotation_panel.set_feedback_store(feedback_store, self.rom.checksum)

            # Start with resume
            self.annotation_panel._start_annotation(
                checkpoint.start_address,
                checkpoint.end_address,
                checkpoint.component_name,
                resume_session_id=session_id,
            )

        except Exception as e:
            QMessageBox.critical(
                self, "Resume Failed",
                f"Failed to resume session: {e}"
            )

    # -------------------------------------------------------------------------
    # ROM5 Packer Methods
    # -------------------------------------------------------------------------

    @Slot()
    def _packer_analyze(self) -> None:
        """Analyze ROM components for packing."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        # Build component list for packer
        components = []
        for comp in self.rom.components:
            # Get component data from ROM
            data = self._get_component_data(comp)
            if data:
                components.append((comp.name, comp.address, len(data), data))

        if not components:
            QMessageBox.warning(
                self, "No Components",
                "No components found in ROM for packing analysis."
            )
            return

        # Get firmware data (last 32K of ROM, typically)
        firmware_data = b''
        if BankId.FF in self.rom.banks:
            bank = self.rom.banks[BankId.FF]
            # Firmware is at the end of $FF bank
            firmware_data = bank.data[-32768:] if len(bank.data) >= 32768 else bank.data

        # Set up packer panel
        self.packer_panel.set_components(components, firmware_data)

        # Switch to packer panel
        self.right_tabs.setCurrentWidget(self.packer_panel)

        # Trigger analysis
        self.packer_panel._on_analyze()

    @Slot()
    def _packer_build(self) -> None:
        """Build a packed ROM."""
        if not self.rom:
            QMessageBox.warning(self, "No ROM", "Please load a ROM file first.")
            return

        # Make sure analysis has been done
        if self.packer_panel._layout is None:
            # Run analysis first
            self._packer_analyze()
            return

        # Trigger build
        self.packer_panel._on_build()

    @Slot()
    def _packer_export_script(self) -> None:
        """Export build script for packed ROM."""
        if self.packer_panel._layout is None:
            QMessageBox.warning(
                self, "No Layout",
                "Please analyze ROM components first."
            )
            return

        from ..core.rom_packer import RomPacker
        packer = RomPacker()
        script = packer.generate_build_script(self.packer_panel._layout)

        path, _ = QFileDialog.getSaveFileName(
            self,
            "Export Build Script",
            "build_rom5.sh",
            "Shell Scripts (*.sh);;All Files (*)"
        )

        if path:
            Path(path).write_text(script)
            self.status_address.setText(f"Build script exported to {path}")

    @Slot()
    def _packer_export_report(self) -> None:
        """Export packing analysis report."""
        self.packer_panel._on_export_report()

    @Slot()
    def _show_packer_panel(self) -> None:
        """Show the ROM5 Packer panel."""
        self.right_tabs.setCurrentWidget(self.packer_panel)

    @Slot(bytes, str)
    def _on_rom_built(self, rom_data: bytes, path: str) -> None:
        """Handle ROM being built by packer."""
        self._last_build_success = True
        self.status_address.setText(f"ROM5 built: {path} ({len(rom_data):,} bytes)")
        self._update_pipeline_progress()  # Update pipeline to show build success

    @Slot(object)
    def _on_packed_layout_ready(self, layout) -> None:
        """Feed a finished packer analysis to the OpenROM export panel.

        The packer emits ``layout_ready`` once ``Analyze`` produces a
        :class:`~romiigs.core.rom_packer.PackedRomLayout`; handing it to
        the export panel enables the "Export Packed ROM" action so the
        deploy story is reachable from a single workflow.
        """
        self.openrom_panel.set_packed_layout(layout)

    @Slot(str, str)
    def _on_openrom_export_complete(self, rom_path: str, config_path: str) -> None:
        """Reflect a completed OpenROM-GS / EPROM export in the status bar."""
        self.status_address.setText(f"Exported ROM image: {rom_path}")

    def _get_component_data(self, comp) -> Optional[bytes]:
        """Get raw data for a component from ROM."""
        if not self.rom:
            return None

        # Find the bank containing this component
        for bank_id, bank in self.rom.banks.items():
            if bank.address <= comp.address < bank.address + len(bank.data):
                offset = comp.address - bank.address
                end = min(offset + comp.size, len(bank.data))
                return bytes(bank.data[offset:end])

        return None

    @Slot(str, object)
    def _on_pipeline_action(self, action_key: str, data: object) -> None:
        """Handle action requests from pipeline progress widget."""
        # Navigate to appropriate panel/view based on action
        action_handlers = {
            "view_entry_points": lambda: self.left_tabs.setCurrentWidget(self.entry_navigator),
            "auto_detect": lambda: self._detect_regions(),
            "view_unclassified": lambda: self._show_unclassified_regions(),
            "view_undocumented": lambda: self.left_tabs.setCurrentWidget(self.function_browser),
            "review_ai": lambda: self.right_tabs.setCurrentWidget(self.annotation_panel),
            "view_validation": lambda: self.right_tabs.setCurrentWidget(self.validation_panel),
            "run_validation": lambda: self._run_validation(),
            "view_patches": lambda: self.right_tabs.setCurrentWidget(self.patch_panel),
            "create_patch": lambda: self.right_tabs.setCurrentWidget(self.patch_panel),
            "build_rom": lambda: self.right_tabs.setCurrentWidget(self.build_panel),
            "view_build": lambda: self.right_tabs.setCurrentWidget(self.build_panel),
        }
        handler = action_handlers.get(action_key)
        if handler:
            handler()
        else:
            self.statusBar().showMessage(f"Action: {action_key}", 3000)

    def _show_unclassified_regions(self) -> None:
        """Navigate to show unclassified regions."""
        # Switch to hex view and highlight unclassified
        self.center_tabs.setCurrentIndex(1)  # Hex view
        self.statusBar().showMessage("Showing unclassified regions", 3000)

    def _run_validation(self) -> None:
        """Trigger validation run."""
        self.right_tabs.setCurrentWidget(self.validation_panel)
        # Could auto-trigger validation here

    # ─── Status bar chip click handlers ───

    @Slot()
    def _on_chip_unclassified(self) -> None:
        """Handle click on unclassified regions chip."""
        self.right_tabs.setCurrentWidget(self.pipeline_widget)
        self.center_tabs.setCurrentIndex(1)  # Hex view
        self.statusBar().showMessage("Navigate to unclassified regions in Pipeline tab", 3000)

    @Slot()
    def _on_chip_ai_pending(self) -> None:
        """Handle click on AI pending review chip."""
        self.right_tabs.setCurrentWidget(self.annotation_panel)
        self.statusBar().showMessage("Review AI-generated annotations", 3000)

    @Slot()
    def _on_chip_errors(self) -> None:
        """Handle click on validation errors chip."""
        self.right_tabs.setCurrentWidget(self.validation_panel)
        self.statusBar().showMessage("View validation errors", 3000)

    @Slot()
    def _on_chip_undocumented(self) -> None:
        """Handle click on undocumented functions chip."""
        self.left_tabs.setCurrentWidget(self.function_browser)
        self.statusBar().showMessage("Browse undocumented functions", 3000)

    def _update_pipeline_progress(self) -> None:
        """Update the pipeline progress widget with current ROM state."""
        if not self.rom:
            return

        # Discover stage: Entry points found
        entry_count = len(self.entry_navigator._entry_points) if hasattr(self.entry_navigator, '_entry_points') else 0
        self.pipeline_widget.update_discover(entry_count, total_expected=0)

        # Classify stage: Region classification
        if self.region_map:
            stats = self.region_map.get_coverage_stats()
            total_bytes = len(self.rom.data)
            unknown_bytes = stats.get(RegionType.UNKNOWN, 0)
            classified_bytes = total_bytes - unknown_bytes

            # Compute unclassified regions (gaps in coverage)
            unclassified_regions = []
            all_regions = self.region_map.all_regions()
            if all_regions:
                # Sort by start address and find gaps
                sorted_regions = sorted(all_regions, key=lambda r: r.start)
                # Get base address from first bank, or use 0
                base_addr = min(bank.address for bank in self.rom.banks.values()) if self.rom.banks else 0
                prev_end = base_addr
                for region in sorted_regions:
                    if region.start > prev_end:
                        # Gap found
                        unclassified_regions.append((prev_end, region.start))
                    prev_end = max(prev_end, region.end)
                # Check for gap at end
                rom_end = base_addr + total_bytes
                if prev_end < rom_end:
                    unclassified_regions.append((prev_end, rom_end))
            self.pipeline_widget.update_classify(classified_bytes, total_bytes, unclassified_regions)
        else:
            self.pipeline_widget.update_classify(0, len(self.rom.data), [])

        # Document stage: Function documentation
        # Count comments and section headers as documentation
        documented_count = 0
        section_count = 0
        if hasattr(self.disasm_view, '_disasm') and self.disasm_view._disasm:
            disasm = self.disasm_view._disasm
            documented_count = len(disasm.comments)
            section_count = len(getattr(disasm, 'section_headers', {}))

        # Total "documentable" items = entry points + estimated code regions
        # Use entry_count as baseline, or a minimum to show progress
        total_documentable = max(entry_count, 100)  # Minimum 100 for reasonable progress display
        documented_total = documented_count + section_count

        ai_pending = getattr(self.annotation_panel, 'pending_review_count', 0)
        self.pipeline_widget.update_document(documented_total, total_documentable, ai_pending)

        # Validate stage
        validation_result = self.validation_panel.get_result() if hasattr(self.validation_panel, 'get_result') else None
        if validation_result:
            self.pipeline_widget.update_validate(
                validation_result.passed,
                validation_result.total_instructions,
                []  # failures list
            )
        else:
            self.pipeline_widget.update_validate(0, 0, [])

        # Edit stage
        patch_count = 1 if (hasattr(self.patch_panel, '_patch') and self.patch_panel._patch is not None) else 0
        has_constraints = hasattr(self.constraints_panel, '_validator') and self.constraints_panel._validator is not None
        self.pipeline_widget.update_edit(patch_count, has_constraints)

        # Build stage
        can_build = validation_result is not None and validation_result.is_valid if validation_result else False
        self.pipeline_widget.update_build(can_build, self._last_build_success)

    def _update_status_chips(self) -> None:
        """Update status bar chips with current counts."""
        if not self.rom or not self.region_map:
            self.status_chips.update_counts(0, 0, 0, 0)
            return

        # Count unclassified bytes/regions
        stats = self.region_map.get_coverage_stats()
        unclassified = stats.get(RegionType.UNKNOWN, 0)
        # Convert to region count (rough estimate - 1 per 256 bytes)
        unclassified_regions = max(1, unclassified // 256) if unclassified > 0 else 0

        # AI pending review (from annotation panel if available)
        ai_pending = getattr(self.annotation_panel, 'pending_review_count', 0)

        # Validation errors (from validation panel if available)
        validation_result = self.validation_panel.get_result() if hasattr(self.validation_panel, 'get_result') else None
        errors = validation_result.failed if validation_result else 0

        # Undocumented functions (rough estimate)
        total_funcs = len(self.entry_navigator._entries) if hasattr(self.entry_navigator, '_entries') else 0
        documented = getattr(self, '_documented_function_count', 0)
        undocumented = max(0, total_funcs - documented)

        self.status_chips.update_counts(
            unclassified=unclassified_regions,
            ai_pending=ai_pending,
            errors=errors,
            undocumented=undocumented
        )

    @Slot(int, str)
    def _on_call_graph_function_selected(self, address: int, name: str) -> None:
        """Handle function selection from call graph."""
        self.status_address.setText(f"Function: {name} at ${address:06X}")
        self._on_address_selected(address)

    def _update_visualization_widgets(self) -> None:
        """Feed the live Call Graph tab with REAL call relationships.

        The former infographic/overview/annotation-stats feeds here drove
        widgets that were never placed in any tab (pruned in the Phase-3
        coherency pass); only the Call Graph remains a live consumer.

        Edges come from :class:`romiigs.core.xref.XRefBuilder`, which
        extracts JSR/JSL/JMP/JML cross-references from the disassembled
        current bank.  Each :class:`CallNode` carries its real
        ``calls_to``/``called_by`` lists so the graph draws arrows; named
        entry points from annotations are layered on for labels.
        """
        if not self.rom:
            return

        call_nodes: dict[int, CallNode] = {}

        # 1) Build real call edges from the current bank's disassembly.
        bank = self.rom.banks.get(self.current_bank) if self.current_bank else None
        if bank is not None and bank.data:
            from ..core.xref import XRefBuilder, XRefType

            # Reuse the disasm view's configured disassembler (symbols,
            # region map, comments) so node names/regions stay consistent.
            disasm = (
                self.disasm_view._disasm
                if self.disasm_view and self.disasm_view._disasm
                else Disassembler()
            )
            builder = XRefBuilder(disasm)
            xref_db = builder.build(bank.data, bank.address)

            bank_base = bank.address & 0xFF0000

            def _normalize(addr: int) -> int:
                """Bank-extend a 16-bit JSR/JMP target to the program bank.

                65816 absolute JSR/JMP stay in the program bank, but the
                disassembler reports their target as a bare 16-bit value.
                Re-attach the current bank so call edges resolve to the
                node that actually lives at that address.
                """
                if addr < 0x10000:
                    return bank_base | addr
                return addr

            # Walk CALL/JUMP edges, building adjacency with normalized
            # (bank-extended) target addresses.
            edges: list[tuple[int, int]] = []
            for xref in xref_db:
                if xref.xref_type not in (XRefType.CALL, XRefType.JUMP):
                    continue
                src = xref.from_address
                dst = _normalize(xref.to_address)
                edges.append((src, dst))

            callees: dict[int, set[int]] = {}
            callers: dict[int, set[int]] = {}
            for src, dst in edges:
                callees.setdefault(src, set()).add(dst)
                callees.setdefault(dst, set())
                callers.setdefault(dst, set()).add(src)
                callers.setdefault(src, set())

            # Resolve a friendly name + component for an address.
            def _name_for(addr: int) -> str:
                sym = disasm.symbols.get(addr) or disasm.symbols.get(addr & 0xFFFF)
                if sym:
                    return sym
                if self.rom:
                    comp = self.rom.get_component_at(addr)
                    if comp:
                        return comp.name
                return f"sub_{addr:06X}"

            def _component_for(addr: int) -> str:
                if self.rom:
                    comp = self.rom.get_component_at(addr)
                    if comp:
                        return comp.name
                return ""

            for addr in callees:
                node_callees = sorted(callees.get(addr, set()))
                node_callers = sorted(callers.get(addr, set()))
                call_nodes[addr] = CallNode(
                    address=addr,
                    name=_name_for(addr),
                    component=_component_for(addr),
                    calls_to=node_callees,
                    called_by=node_callers,
                    is_entry_point=not node_callers,
                    is_leaf=not node_callees,
                )

        # 2) Layer named entry points from annotations on top so they
        #    appear (and keep their rich names) even with no outgoing edges.
        if self.annotations:
            for rep in self.annotations.rich_entry_points:
                existing = call_nodes.get(rep.address)
                if existing is not None:
                    # Keep discovered edges; prefer the annotation name.
                    existing.name = rep.name
                    existing.component = rep.component or existing.component
                    existing.is_entry_point = True
                else:
                    call_nodes[rep.address] = CallNode(
                        address=rep.address,
                        name=rep.name,
                        component=rep.component,
                        is_entry_point=True,
                        is_leaf=True,
                    )

        if call_nodes:
            self.call_graph.set_call_data(call_nodes)

    # ------------------------------------------------------------------
    # Window state persistence
    # ------------------------------------------------------------------

    def closeEvent(self, event: QCloseEvent) -> None:
        """Save window state before closing."""
        self._save_settings()
        super().closeEvent(event)

    def _save_settings(self) -> None:
        """Save window geometry and splitter positions to QSettings."""
        settings = QSettings("RosettaToolchain", "RomExplorer")

        # Save window geometry
        settings.setValue("geometry", self.saveGeometry())
        settings.setValue("windowState", self.saveState())

        # Save splitter positions
        settings.setValue("mainSplitter", self.main_splitter.saveState())

        # Save active tab indices (skip minimize tab at index 0)
        settings.setValue("leftTabIndex", self.left_tabs.currentIndex())
        settings.setValue("centerTabIndex", self.center_tabs.currentIndex())
        settings.setValue("rightTabIndex", self.right_tabs.currentIndex())

        # Save collapse states
        settings.setValue("leftPanelCollapsed", self._left_panel_collapsed)
        settings.setValue("centerPanelCollapsed", self._center_panel_collapsed)
        settings.setValue("rightPanelCollapsed", self._right_panel_collapsed)

    def _restore_settings(self) -> None:
        """Restore window geometry and splitter positions from QSettings."""
        settings = QSettings("RosettaToolchain", "RomExplorer")

        # Restore window geometry
        geometry = settings.value("geometry")
        if geometry:
            self.restoreGeometry(geometry)

        window_state = settings.value("windowState")
        if window_state:
            self.restoreState(window_state)

        # Restore splitter positions
        main_state = settings.value("mainSplitter")
        if main_state:
            self.main_splitter.restoreState(main_state)

        # Restore active tab indices
        left_idx = settings.value("leftTabIndex", type=int)
        if left_idx is not None and 1 <= left_idx < self.left_tabs.count():
            self.left_tabs.setCurrentIndex(left_idx)

        center_idx = settings.value("centerTabIndex", type=int)
        if center_idx is not None and 1 <= center_idx < self.center_tabs.count():
            self.center_tabs.setCurrentIndex(center_idx)

        right_idx = settings.value("rightTabIndex", type=int)
        if right_idx is not None and 1 <= right_idx < self.right_tabs.count():
            self.right_tabs.setCurrentIndex(right_idx)
