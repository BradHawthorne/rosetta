"""Reusable UI widgets."""

from .entry_navigator import EntryNavigatorWidget, EntryPoint, KNOWN_ENTRY_POINTS
from .function_browser import FunctionBrowserWidget
from .dependency_graph import DependencyGraphWidget
from .source_correlation import SourceCorrelationWidget
from .annotation_panel import AnnotationPanel, OllamaConfigDialog
from .packer_panel import PackerPanel
from .openrom_panel import OpenRomPanel
from .rom_tree import RomTreeWidget
from .dashboard import DashboardWidget
from .call_graph import CallGraphWidget, CallNode
from .doc_viewer import DocViewerWidget
from .validation_panel import ValidationPanel
from .patch_panel import PatchPanel
from .variant_panel import VariantPanel
from .bank_layout_editor import BankLayoutEditor, LayoutComponent, LayoutBank

__all__ = [
    "EntryNavigatorWidget",
    "EntryPoint",
    "KNOWN_ENTRY_POINTS",
    "FunctionBrowserWidget",
    "DependencyGraphWidget",
    "SourceCorrelationWidget",
    "AnnotationPanel",
    "OllamaConfigDialog",
    "PackerPanel",
    "OpenRomPanel",
    "RomTreeWidget",
    "DashboardWidget",
    # Visualization widgets
    "CallGraphWidget",
    "CallNode",
    # Documentation
    "DocViewerWidget",
    # Validation
    "ValidationPanel",
    # Patch
    "PatchPanel",
    # Variant
    "VariantPanel",
    # Bank Layout Editor
    "BankLayoutEditor",
    "LayoutComponent",
    "LayoutBank",
]
