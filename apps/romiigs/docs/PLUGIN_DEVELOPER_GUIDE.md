# romiigs Plugin Developer Guide

> **STATUS: ASPIRATIONAL / NOT YET IMPLEMENTED.**
> The plugin framework described below is a *design specification*, not shipping
> code. As of this revision there is **no `romiigs.plugins` package in the
> source tree** — the `src/romiigs/plugins/` directory does not exist at all
> (verified: no directory, no `plugin_base.py`, no `loader.py`, no
> `plugins/builtin/`), and **nothing in the codebase imports `romiigs.plugins`**. The "6 built-in plugins" (Signature Scanner, String
> Finder, Checksum Validator, IPS Export, BPS Export, Region Detector) do **not
> exist as plugins** — their underlying capabilities ship directly in the core
> and are invoked without any plugin layer:
>
> | "Plugin" (proposed) | Where the capability actually lives today |
> |---|---|
> | Signature Scanner | `cli/check_signatures.py` (the `romiigs-cli signatures` subcommand) |
> | String Finder | `core/pattern_search.py` |
> | Checksum Validator | `core/rom_file.py` (`RomFile.checksum` / per-bank MD5 fingerprints) |
> | IPS Export / BPS Export | `core/patch_engine.py` (`PatchEngine`, `PatchFormat.IPS`/`.BPS`) |
> | Region Detector | `core/detection_engine.py` (`DetectionEngine`) + `core/detectors/` (`BaseDetector` + 6 subclasses → 19 `RegionType` values) |
>
> Treat every code sample, import path (`from romiigs.plugins.plugin_base import ...`),
> and API table in this document as a **proposed contract to be built**, not a
> working API. The package uses a `src/` layout with import root `romiigs`, so
> real modules resolve as `from romiigs.core import RomFile` — only the
> `romiigs.plugins.*` paths in this guide are unbuilt. The proposed
> `rom.base_address` accessor is likewise not yet a `RomFile` attribute (the
> absolute bank base is derived from bank IDs today). Do not write code against
> this guide expecting it to run. When the framework is actually implemented,
> remove this banner and reconcile the README "Plugins" claims to match.

This guide explains how to create plugins that extend romiigs's functionality for analyzing Apple IIGS ROM files.

## Plugin Architecture Overview

romiigs uses a modular plugin system with:

- **Plugin Base Classes**: Abstract interfaces in `plugin_base.py`
- **Plugin Registry**: Manages loaded plugin instances
- **Plugin Loader**: Discovers and loads plugins from builtin and external sources
- **Plugin Categories**: ANALYSIS, EXPORT, IMPORT, VIEW, TOOL

```
┌─────────────────────────────────────────────────────────────┐
│                   romiigs Core                          │
│  ┌────────────┐  ┌──────────────┐  ┌────────────────────┐   │
│  │ RomFile    │  │ Disassembler │  │ RegionMap          │   │
│  └─────┬──────┘  └──────┬───────┘  └─────────┬──────────┘   │
│        └────────────────┼────────────────────┘              │
├─────────────────────────┼───────────────────────────────────┤
│               ┌─────────▼─────────┐                         │
│               │  Plugin Registry  │                         │
│               │  (global instance)│                         │
│               └─────────┬─────────┘                         │
│     ┌───────────┬───────┼───────┬───────────┐               │
│     ▼           ▼       ▼       ▼           ▼               │
│  ┌──────┐  ┌────────┐ ┌────┐ ┌──────┐  ┌────────┐          │
│  │Builtin│ │Analysis│ │View│ │Export│  │External│          │
│  │Plugins│ │Plugins │ │Plug│ │Plugins│ │ Plugins│          │
│  └──────┘  └────────┘ └────┘ └──────┘  └────────┘          │
└─────────────────────────────────────────────────────────────┘
```

### Plugin Lifecycle

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                         Plugin Lifecycle                                     │
│                                                                              │
│  Application Start                                                          │
│        │                                                                     │
│        ▼                                                                     │
│  ┌─────────────────┐                                                        │
│  │  PluginLoader   │                                                        │
│  │  .load_all()    │                                                        │
│  └────────┬────────┘                                                        │
│           │                                                                  │
│           ├──────────────────────────┐                                      │
│           │                          │                                      │
│           ▼                          ▼                                      │
│  ┌─────────────────┐       ┌─────────────────┐                             │
│  │ Load Builtin    │       │ Discover        │                             │
│  │ Plugins         │       │ External        │                             │
│  │ (from package)  │       │ (*_plugin.py)   │                             │
│  └────────┬────────┘       └────────┬────────┘                             │
│           │                          │                                      │
│           └──────────┬───────────────┘                                      │
│                      ▼                                                       │
│  ┌──────────────────────────────────────────────────────────────────────┐  │
│  │                     For each plugin class:                            │  │
│  │                                                                       │  │
│  │   ┌─────────────┐    ┌─────────────┐    ┌─────────────┐              │  │
│  │   │ Instantiate │───▶│  Register   │───▶│  Enable     │              │  │
│  │   │ plugin()    │    │ (registry)  │    │ (init call) │              │  │
│  │   └─────────────┘    └─────────────┘    └──────┬──────┘              │  │
│  │                                                │                      │  │
│  │                                                ▼                      │  │
│  │                                         initialize()                  │  │
│  │                                         returns True?                 │  │
│  │                                           │      │                    │  │
│  │                                          Yes    No                    │  │
│  │                                           │      │                    │  │
│  │                                           ▼      ▼                    │  │
│  │                                     [Enabled] [Disabled]              │  │
│  │                                                                       │  │
│  └──────────────────────────────────────────────────────────────────────┘  │
│                      │                                                       │
│                      ▼                                                       │
│  ┌──────────────────────────────────────────────────────────────────────┐  │
│  │                     Plugin Ready for Use                              │  │
│  │                                                                       │  │
│  │  User triggers action (menu click, context menu, etc.)               │  │
│  │                      │                                                │  │
│  │                      ▼                                                │  │
│  │              ┌─────────────┐                                          │  │
│  │              │  execute()  │ ←── with rom, **kwargs                  │  │
│  │              └──────┬──────┘                                          │  │
│  │                     │                                                 │  │
│  │                     ▼                                                 │  │
│  │              ┌─────────────┐                                          │  │
│  │              │PluginResult │ ←── success, message, data              │  │
│  │              └──────┬──────┘                                          │  │
│  │                     │                                                 │  │
│  │                     ▼                                                 │  │
│  │              UI displays results                                      │  │
│  │                                                                       │  │
│  └──────────────────────────────────────────────────────────────────────┘  │
│                      │                                                       │
│                      ▼                                                       │
│  Application Shutdown                                                       │
│        │                                                                     │
│        ▼                                                                     │
│  ┌─────────────────┐                                                        │
│  │   For each      │                                                        │
│  │   enabled       │───▶ shutdown()                                         │
│  │   plugin        │                                                        │
│  └─────────────────┘                                                        │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Plugin Class Hierarchy

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                       Plugin Class Hierarchy                                 │
│                                                                              │
│                           ┌────────────┐                                    │
│                           │  Plugin    │ (Abstract Base)                    │
│                           │            │                                    │
│                           │ • info     │ (property, abstract)               │
│                           │ • execute  │ (method, abstract)                 │
│                           │ • init     │ (method, optional)                 │
│                           │ • shutdown │ (method, optional)                 │
│                           │ • menu_items│ (method, optional)                │
│                           └─────┬──────┘                                    │
│                                 │                                           │
│          ┌──────────────────────┼──────────────────────┐                   │
│          │                      │                      │                   │
│          ▼                      ▼                      ▼                   │
│  ┌───────────────┐    ┌───────────────┐    ┌───────────────┐              │
│  │AnalysisPlugin│    │  ViewPlugin   │    │ ExportPlugin  │              │
│  │               │    │               │    │               │              │
│  │ • analyze()  │    │ • create_     │    │ • export()    │              │
│  │   (abstract) │    │   widget()    │    │   (abstract)  │              │
│  │               │    │   (abstract) │    │               │              │
│  │ Returns:     │    │               │    │ • get_file_   │              │
│  │ list[Finding]│    │ Returns:      │    │   filter()    │              │
│  │               │    │ QWidget      │    │   (abstract)  │              │
│  └───────────────┘    └───────────────┘    └───────────────┘              │
│          │                      │                      │                   │
│          ▼                      ▼                      ▼                   │
│  ┌───────────────┐    ┌───────────────┐    ┌───────────────┐              │
│  │Your Analysis  │    │Your View      │    │Your Export    │              │
│  │Plugin         │    │Plugin         │    │Plugin         │              │
│  │               │    │               │    │               │              │
│  │signature_     │    │hex_dump_      │    │ips_export_    │              │
│  │scanner.py     │    │view.py        │    │plugin.py      │              │
│  └───────────────┘    └───────────────┘    └───────────────┘              │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Plugin Discovery

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                        Plugin Discovery Process                              │
│                                                                              │
│  Search Paths (in order):                                                   │
│                                                                              │
│  1. Builtin Plugins                                                         │
│     └── romiigs/plugins/builtin/                                       │
│         ├── signature_scanner.py                                            │
│         ├── string_finder.py                                                │
│         ├── checksum_validator.py                                           │
│         ├── region_detector.py                                              │
│         ├── ips_export.py                                                   │
│         └── bps_export.py                                                   │
│                                                                              │
│  2. User Plugins                                                            │
│     └── ~/.romiigs/plugins/                                            │
│         └── *_plugin.py  ←── Your plugins here!                            │
│                                                                              │
│  3. Custom Search Paths                                                     │
│     └── Added via loader.add_search_path()                                  │
│                                                                              │
│  Discovery Rules:                                                           │
│  ┌───────────────────────────────────────────────────────────────────────┐ │
│  │ • File must end with _plugin.py                                       │ │
│  │ • Must contain a class inheriting from Plugin                         │ │
│  │ • Class name must not start with underscore (_)                       │ │
│  │ • Plugin ID must be unique across all plugins                         │ │
│  └───────────────────────────────────────────────────────────────────────┘ │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Quick Start: Creating a Simple Plugin

### Step 1: Create a Plugin File

Create a new file ending with `_plugin.py`:

```python
# my_analyzer_plugin.py
from romiigs.plugins.plugin_base import (
    AnalysisPlugin, PluginInfo, PluginCategory, Finding, FindingSeverity
)

class MyAnalyzerPlugin(AnalysisPlugin):
    """Example analysis plugin."""

    @property
    def info(self) -> PluginInfo:
        return PluginInfo(
            id="my_analyzer",
            name="My Analyzer",
            version="1.0.0",
            category=PluginCategory.ANALYSIS,
            description="Analyzes ROM for custom patterns",
            author="Your Name",
        )

    def analyze(self, rom) -> list[Finding]:
        findings = []

        # Search for a pattern
        data = bytes(rom.data)
        pattern = b"IIGS"
        pos = data.find(pattern)

        if pos != -1:
            findings.append(Finding(
                title="IIGS Marker Found",
                description="Found Apple IIGS identification",
                severity=FindingSeverity.INFO,
                offset=pos,
                address=rom.base_address + pos,
            ))

        return findings
```

### Step 2: Install the Plugin

Copy the plugin file to the user plugins directory:

- **Windows**: `%USERPROFILE%\.romiigs\plugins\`
- **macOS/Linux**: `~/.romiigs/plugins/`

romiigs discovers files matching `*_plugin.py` in this directory.

### Step 3: Enable and Use

1. Restart romiigs
2. The plugin appears in Tools > Analysis menu
3. Load a ROM and run your analysis

## Plugin Base Classes

### `Plugin` (Abstract Base)

All plugins inherit from this class:

```python
class Plugin(ABC):
    @property
    @abstractmethod
    def info(self) -> PluginInfo:
        """Return plugin metadata."""
        pass

    def initialize(self) -> bool:
        """Initialize plugin. Return True on success."""
        return True

    def shutdown(self) -> None:
        """Clean up resources."""
        pass

    @abstractmethod
    def execute(self, rom=None, **kwargs) -> PluginResult:
        """Execute main functionality."""
        pass

    def get_menu_items(self) -> list[tuple[str, str]]:
        """Return (menu_path, action_name) tuples."""
        return []

    def get_context_menu_items(self) -> list[tuple[str, str]]:
        """Return context menu items."""
        return []
```

### `AnalysisPlugin`

For plugins that scan and analyze ROMs:

```python
class AnalysisPlugin(Plugin):
    @abstractmethod
    def analyze(self, rom: RomFile) -> list[Finding]:
        """Analyze ROM and return findings."""
        pass
```

The `execute()` method is implemented to call `analyze()` and wrap results.

### `ViewPlugin`

For plugins that provide custom UI widgets:

```python
class ViewPlugin(Plugin):
    @abstractmethod
    def create_widget(self, parent=None) -> QWidget:
        """Create and return the plugin's widget."""
        pass
```

### `ExportPlugin`

For plugins that export ROM data to other formats:

```python
class ExportPlugin(Plugin):
    @abstractmethod
    def get_file_filter(self) -> str:
        """Return file dialog filter string."""
        pass

    @abstractmethod
    def export(self, rom: RomFile, output_path: str, **kwargs) -> PluginResult:
        """Export ROM data to a file."""
        pass
```

## Data Structures

### `PluginInfo`

```python
@dataclass
class PluginInfo:
    id: str                   # Unique identifier
    name: str                 # Display name
    version: str              # Version string
    category: PluginCategory  # ANALYSIS, EXPORT, IMPORT, VIEW, TOOL
    description: str = ""     # Description
    author: str = ""          # Author name
    requires: list[str] = []  # Required plugin IDs
```

### `PluginResult`

```python
@dataclass
class PluginResult:
    success: bool
    message: str = ""
    data: Any = None          # Plugin-specific result
    errors: list[str] = []
```

### `Finding`

For analysis plugins:

```python
@dataclass
class Finding:
    title: str
    description: str
    severity: FindingSeverity  # INFO, WARNING, ERROR, CRITICAL
    address: Optional[int]     # ROM address
    offset: Optional[int]      # File offset
    component: Optional[str]   # Component name
    data: Any = None           # Additional data
```

## Working with ROM Data

### Accessing ROM Data

```python
def analyze(self, rom: RomFile) -> list[Finding]:
    # Get raw bytes
    data = bytes(rom.data)

    # Get ROM properties
    size = len(rom.data)
    base_address = rom.base_address  # e.g., 0xFC0000
    rom_type = rom.rom_type          # RomType enum

    # Get banks
    for bank_id, bank in rom.banks.items():
        bank_data = bank.data
        bank_start = bank.start_address
```

### Converting Between Offsets and Addresses

```python
def offset_to_address(offset: int, base: int = 0xFC0000) -> int:
    """Convert file offset to ROM address."""
    return base + offset

def address_to_offset(address: int, base: int = 0xFC0000) -> int:
    """Convert ROM address to file offset."""
    return address - base

# Example
offset = 0x10000  # File offset
address = 0xFD0000  # ROM address (bank $FD)
```

### Working with 65816 Addresses

Apple IIGS ROM uses 24-bit addresses:

```
$BBAAAA
 │ │
 │ └── 16-bit offset within bank (0x0000-0xFFFF)
 └──── 8-bit bank number ($FC-$FF for ROM)
```

```python
def split_address(address: int) -> tuple[int, int]:
    """Split 24-bit address into bank and offset."""
    bank = (address >> 16) & 0xFF
    offset = address & 0xFFFF
    return bank, offset

def make_address(bank: int, offset: int) -> int:
    """Combine bank and offset into 24-bit address."""
    return (bank << 16) | (offset & 0xFFFF)

# ROM bank mapping (256KB ROM)
# File offset 0x00000-0x0FFFF -> Bank $FC
# File offset 0x10000-0x1FFFF -> Bank $FD
# File offset 0x20000-0x2FFFF -> Bank $FE
# File offset 0x30000-0x3FFFF -> Bank $FF
```

## Adding Menu Items

### Main Menu

```python
def get_menu_items(self) -> list[tuple[str, str]]:
    return [
        ("Tools/Analysis", "My Custom Scan"),      # Adds to Tools > Analysis submenu
        ("Tools/Export", "Export to My Format"),   # Adds to Tools > Export submenu
    ]
```

### Context Menu

```python
def get_context_menu_items(self) -> list[tuple[str, str]]:
    return [
        ("", "Analyze Selection"),  # Top-level context menu item
        ("Analysis", "Deep Scan"),  # Under Analysis submenu
    ]
```

## Example: Complete Analysis Plugin

```python
"""Toolbox Call Finder Plugin.

Finds toolbox calls in 65816 code by scanning for JSL $E10000 sequences.
"""

from typing import TYPE_CHECKING
from romiigs.plugins.plugin_base import (
    AnalysisPlugin, PluginInfo, PluginCategory, Finding, FindingSeverity
)

if TYPE_CHECKING:
    from romiigs.core import RomFile


# Toolbox call numbers for common tools.
# Full call numbers encode as (function_index << 8) | tool_number, so each
# tool set's StartUp (function $02) is $02NN where NN is the tool number.
# Values below match src/romiigs/core/toolbox_numbers.py.
TOOLBOX_NAMES = {
    0x0201: "TLStartUp",    # Tool Locator (tool $01)
    0x0202: "MMStartUp",    # Memory Manager (tool $02)
    0x0203: "MTStartUp",    # Miscellaneous Tools (tool $03)
    0x0204: "QDStartUp",    # QuickDraw II (tool $04)
    0x0205: "DeskStartUp",  # Desk Manager (tool $05)
    0x0206: "EMStartUp",    # Event Manager (tool $06)
    # Add more as needed (see romiigs.core.toolbox_numbers)...
}


class ToolboxCallFinderPlugin(AnalysisPlugin):
    """Finds toolbox calls in ROM code."""

    @property
    def info(self) -> PluginInfo:
        return PluginInfo(
            id="toolbox_call_finder",
            name="Toolbox Call Finder",
            version="1.0.0",
            category=PluginCategory.ANALYSIS,
            description="Locates JSL $E10000 toolbox dispatch calls",
            author="romiigs Team",
        )

    def get_menu_items(self) -> list[tuple[str, str]]:
        return [("Tools/Analysis", "Find Toolbox Calls")]

    def analyze(self, rom: "RomFile") -> list[Finding]:
        findings = []
        data = bytes(rom.data)

        # JSL $E10000 = 22 00 00 E1
        pattern = bytes([0x22, 0x00, 0x00, 0xE1])
        pos = 0

        while True:
            pos = data.find(pattern, pos)
            if pos == -1:
                break

            # Tool number is in the 2 bytes before JSL
            if pos >= 2:
                tool_num = data[pos - 2] | (data[pos - 1] << 8)
                tool_name = TOOLBOX_NAMES.get(tool_num, f"Tool ${tool_num:04X}")

                address = rom.base_address + pos
                findings.append(Finding(
                    title="Toolbox Call",
                    description=f"Call to {tool_name}",
                    severity=FindingSeverity.INFO,
                    offset=pos,
                    address=address,
                    data={'tool_number': tool_num},
                ))

            pos += 1

        return findings
```

## Example: Export Plugin

```python
"""Intel HEX Export Plugin.

Exports ROM data in Intel HEX format for EPROM programmers.
"""

from romiigs.plugins.plugin_base import (
    ExportPlugin, PluginInfo, PluginCategory, PluginResult
)


class IntelHexExportPlugin(ExportPlugin):
    """Exports ROM to Intel HEX format."""

    @property
    def info(self) -> PluginInfo:
        return PluginInfo(
            id="intel_hex_export",
            name="Intel HEX Export",
            version="1.0.0",
            category=PluginCategory.EXPORT,
            description="Exports ROM as Intel HEX file",
            author="romiigs Team",
        )

    def get_file_filter(self) -> str:
        return "Intel HEX (*.hex);;All Files (*)"

    def export(self, rom, output_path: str, **kwargs) -> PluginResult:
        try:
            lines = []
            data = bytes(rom.data)
            record_size = 16  # Bytes per record

            for offset in range(0, len(data), record_size):
                chunk = data[offset:offset + record_size]
                byte_count = len(chunk)
                address = offset & 0xFFFF
                record_type = 0x00  # Data record

                # Calculate checksum
                checksum = byte_count + (address >> 8) + (address & 0xFF) + record_type
                checksum += sum(chunk)
                checksum = (~checksum + 1) & 0xFF

                # Format record
                hex_data = ''.join(f'{b:02X}' for b in chunk)
                line = f':{byte_count:02X}{address:04X}{record_type:02X}{hex_data}{checksum:02X}'
                lines.append(line)

                # Extended address record every 64KB
                if (offset + record_size) % 0x10000 == 0 and (offset + record_size) < len(data):
                    ext_addr = ((offset + record_size) >> 16) & 0xFFFF
                    ext_checksum = (~(2 + 4 + (ext_addr >> 8) + (ext_addr & 0xFF)) + 1) & 0xFF
                    lines.append(f':02000004{ext_addr:04X}{ext_checksum:02X}')

            # EOF record
            lines.append(':00000001FF')

            with open(output_path, 'w') as f:
                f.write('\n'.join(lines))

            return PluginResult(
                success=True,
                message=f"Exported {len(data)} bytes to {output_path}"
            )

        except Exception as e:
            return PluginResult(
                success=False,
                message=f"Export failed: {e}",
                errors=[str(e)]
            )
```

## Example: View Plugin

```python
"""Hex Dump View Plugin.

Provides a custom hex dump visualization with annotations.
"""

from PySide6.QtWidgets import QWidget, QVBoxLayout, QTextEdit
from PySide6.QtGui import QFont
from romiigs.plugins.plugin_base import (
    ViewPlugin, PluginInfo, PluginCategory
)


class HexDumpViewPlugin(ViewPlugin):
    """Custom hex dump visualization."""

    @property
    def info(self) -> PluginInfo:
        return PluginInfo(
            id="hex_dump_view",
            name="Hex Dump View",
            version="1.0.0",
            category=PluginCategory.VIEW,
            description="Annotated hex dump visualization",
            author="romiigs Team",
        )

    def create_widget(self, parent=None) -> QWidget:
        widget = QWidget(parent)
        layout = QVBoxLayout(widget)

        self._text_edit = QTextEdit()
        self._text_edit.setReadOnly(True)
        self._text_edit.setFont(QFont("Consolas", 10))
        layout.addWidget(self._text_edit)

        return widget

    def update_data(self, data: bytes, base_address: int = 0):
        """Update the hex dump display."""
        lines = []
        for offset in range(0, len(data), 16):
            chunk = data[offset:offset + 16]
            address = base_address + offset

            hex_part = ' '.join(f'{b:02X}' for b in chunk)
            ascii_part = ''.join(chr(b) if 32 <= b < 127 else '.' for b in chunk)

            lines.append(f'${address:06X}: {hex_part:<48} {ascii_part}')

        self._text_edit.setPlainText('\n'.join(lines))
```

## Plugin Discovery and Loading

### Automatic Discovery

romiigs automatically loads plugins from:

1. **Builtin plugins**: `romiigs/plugins/builtin/`
2. **User plugins**: `~/.romiigs/plugins/`
3. **Custom paths**: Added via `loader.add_search_path()`

Plugin files must:
- End with `_plugin.py`
- Contain a class that inherits from `Plugin`
- Have a non-private class name (no leading `_`)

### Manual Registration

```python
from romiigs.plugins.loader import get_registry, get_loader

# Get global registry
registry = get_registry()

# Register a plugin manually
my_plugin = MyCustomPlugin()
registry.register(my_plugin)
registry.enable(my_plugin.info.id)

# Or use the loader
loader = get_loader()
loader.add_search_path(Path('/my/custom/plugins'))
loader.load_all()
```

## Best Practices

### Performance

1. **Avoid repeated scans** - Cache results when possible
2. **Use efficient patterns** - Prefer `bytes.find()` over regex for simple patterns
3. **Limit findings** - For common patterns, cap results or only report first occurrence
4. **Chunk large operations** - For full-ROM scans, process in chunks

### Error Handling

```python
def analyze(self, rom) -> list[Finding]:
    findings = []
    try:
        # Analysis code
        pass
    except Exception as e:
        findings.append(Finding(
            title="Analysis Error",
            description=str(e),
            severity=FindingSeverity.ERROR,
        ))
    return findings
```

### Documentation

- Use clear docstrings for plugin classes
- Document all public methods
- Include usage examples in plugin description

### Testing

```python
import pytest
from my_plugin import MyAnalyzerPlugin
from romiigs.core import RomFile

class TestMyAnalyzerPlugin:
    def test_basic_analysis(self):
        plugin = MyAnalyzerPlugin()

        # Create test ROM data
        test_data = bytes([0xFF] * 1024)
        rom = RomFile(data=bytearray(test_data))

        findings = plugin.analyze(rom)
        assert isinstance(findings, list)
```

## API Reference

### Plugin Registry Methods

| Method | Description |
|--------|-------------|
| `register(plugin)` | Register a plugin instance |
| `unregister(plugin_id)` | Unregister and shutdown plugin |
| `get(plugin_id)` | Get plugin by ID |
| `enable(plugin_id)` | Initialize and enable plugin |
| `disable(plugin_id)` | Disable plugin (keep registered) |
| `is_enabled(plugin_id)` | Check if plugin is enabled |
| `all_plugins` | List all registered plugins |
| `enabled_plugins` | List enabled plugins |
| `get_by_category(cat)` | List plugins by category |

### Plugin Loader Methods

| Method | Description |
|--------|-------------|
| `add_search_path(path)` | Add directory to search |
| `load_builtin_plugins()` | Load built-in plugins |
| `discover_plugins()` | Find plugins in search paths |
| `load_all()` | Load builtin + discovered plugins |

## See Also

- [AI Setup Guide](AI_SETUP_GUIDE.md) - AI annotation configuration
- [Region Detection](REGION_DETECTION.md) - how the `DetectionEngine` + `core/detectors/` classify ROM regions
- [Toolbox Index](../../../docs/api/toolbox/INDEX.md) - Apple IIGS toolbox reference (repo-root `docs/api/toolbox`, resolved at runtime by `core/paths.py:find_toolbox_docs`)
