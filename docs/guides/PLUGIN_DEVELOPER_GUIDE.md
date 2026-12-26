# romiigs Extension Guide (Detectors, Patch Formats & Plugins)

This guide explains how to extend `romiigs` — the PySide6 ROM explorer/editor in
`apps/romiigs` — for analyzing and transforming Apple IIGS ROM files.

> **Status (2026-07-13).** The stand-alone *plugin loader/registry* that earlier
> revisions of this guide described (`romiigs.plugins.plugin_base`, a `PluginRegistry`,
> a `PluginLoader` that discovered `*_plugin.py` files under `~/.romiigs/plugins/`) was
> **never wired into the GUI and has been archived** during the post-reorg consolidation.
> It is **not** part of the shipping build. The only piece that was promoted into the
> live code base is the BPS/IPS patch logic, now a plain utility module
> (`romiigs.core.patch_formats`). See [Historical note](#historical-note-the-former-plugin-loader).
>
> `romiigs` is extended **today** through two real, in-tree mechanisms:
>
> 1. **Region detectors** — subclasses of `BaseDetector` orchestrated by the
>    `DetectionEngine` (`romiigs.core.detectors`, `romiigs.core.detection_engine`).
>    This is the analysis-extension point.
> 2. **Patch-format utilities** — `BPSPatch` / `IPSPatch` in
>    `romiigs.core.patch_formats`.
>
> Every code example below is verified against the current source
> (`apps/romiigs/src/romiigs/`).

## How romiigs is extended today

The analysis core is a **detection pipeline**: a `DetectionEngine` runs a fixed,
priority-ordered list of `BaseDetector` instances over a ROM's bytes and accumulates
their output into a single `RegionMap`. Each byte of the ROM ends up classified as
code, string, table, pointer, fill, vector, etc. The GUI, the CLI, and any extension
you write all consume that same `RegionMap`.

```
        RomFile.data (bytearray)
                │
                ▼
   ┌─────────────────────────────────────────────┐
   │            DetectionEngine                    │
   │  detectors sorted by .priority (low → high)   │
   │                                               │
   │   VectorDetector   (priority 10)              │
   │   FillDetector     (priority 20)              │
   │   StringDetector   (…)                        │
   │   CodeDetector                                │
   │   TableDetector                               │
   │   PointerDetector                             │
   │        │  each .detect(data, base, map) ─┐    │
   │        ▼                                 │    │
   │   list[Region] ──── map.add_region() ────┘    │
   └───────────────────────┬───────────────────────┘
                           │
                           ▼
                    RegionMap  ──►  UI / export / analysis
```

Detectors are instantiated in a hard-coded list inside
`DetectionEngine.__init__` (`romiigs/core/detection_engine.py`) and then sorted by
`priority`. **There is no dynamic discovery of external files** — adding a detector is
an in-tree edit (add your class to that list, or register it programmatically before
calling `run_all()`; see [Registering a detector](#registering-a-detector)).

## Region detectors

A detector inspects raw ROM bytes and returns a list of classified `Region`s. It does
**not** mutate the `RegionMap` itself — the engine adds the returned regions (with
`allow_overlap=True`), and overlaps are resolved by the `RegionSource` authority ladder.

### `BaseDetector` (abstract base)

`romiigs/core/detectors/base.py`:

```python
from abc import ABC, abstractmethod
from romiigs.core.region_map import Region, RegionMap


class BaseDetector(ABC):
    """Abstract base class for region detectors."""

    @property
    @abstractmethod
    def name(self) -> str:
        """Unique name for this detector."""
        ...

    @property
    def priority(self) -> int:
        """Execution priority (0 = highest, 100 = lowest)."""
        return 50

    @abstractmethod
    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        """Analyze *data* and return detected regions.

        Args:
            data:         Raw ROM byte data to analyze.
            base_address: Base address of *data* in the ROM address space.
            region_map:   The current map (may already hold regions from
                          higher-priority detectors — inspect it to avoid
                          reclassifying bytes another detector already owns).
            **kwargs:     Detector-specific configuration.

        Returns:
            List of Region objects. The caller adds them to the map.
        """
        ...
```

Two contract details worth noting:

- **`priority` is lowest-first.** `0` runs first (highest authority in ordering), `100`
  runs last. The built-ins range from `VectorDetector` (early) to `PointerDetector`
  (late), so a detector that depends on earlier results should pick a higher number.
- **Regions are non-destructive suggestions.** Because the engine adds every returned
  region with `allow_overlap=True`, whether your region "wins" a contested byte range is
  decided by its `RegionSource` value, not by return order.

### The `Region` data model

`romiigs/core/region_map.py`:

```python
@dataclass
class Region:
    start: int                 # inclusive start address
    end: int                   # EXCLUSIVE end address  (size == end - start)
    region_type: RegionType    # what the bytes are
    source: RegionSource       # who classified them (authority tier)
    label: str = ""
    metadata: dict = field(default_factory=dict)
```

`RegionType` members (the classification vocabulary):
`UNKNOWN`, `CODE`, `DATA_BYTE`, `DATA_WORD`, `DATA_LONG`, `DATA_DWORD`,
`STRING_ASCII`, `STRING_HIGH`, `STRING_PASCAL`, `STRING_C`,
`TABLE_JUMP`, `TABLE_DISPATCH`, `TABLE_DATA`, `POINTER`, `POINTER_TABLE`,
`STRUCTURE`, `FILL`, `HEADER`, `VECTOR`.

### The `RegionSource` authority ladder

When two regions overlap, the higher `RegionSource` value wins. This is how a
user override survives auto-detection, and it is the tier a detector should stamp on its
output. The enum (`region_map.py`) is:

```
 value  RegionSource        meaning
 ─────  ──────────────────  ─────────────────────────────────────────
   10   AUTO_DETECTED       output of the built-in detectors
   20   PLUGIN              reserved tier for extension-contributed regions
   30   ANNOTATION          user annotations
   40   JSON_DEFINITION     region definitions loaded from JSON
   45   AI_ANNOTATION       AI-generated annotations
   50   LISTING_FILE        regions derived from an assembler listing
   60   USER_OVERRIDE       explicit manual override (always wins)
                     ▲  higher value = higher authority (overrides below)
```

Extensions that want their findings to outrank raw auto-detection but stay below user
intent should stamp `RegionSource.PLUGIN`.

### Worked example: a marker detector

A minimal detector that flags an identification marker in the ROM. It follows the same
shape as the built-in `FillDetector` (`romiigs/core/detectors/fill_detector.py`): it
checks `region_map.get_region_at()` so it never clobbers a byte a higher-priority
detector already claimed.

```python
from romiigs.core.detectors.base import BaseDetector
from romiigs.core.region_map import Region, RegionMap, RegionType, RegionSource


class MarkerDetector(BaseDetector):
    """Flags occurrences of an ASCII marker as HEADER regions."""

    def __init__(self, marker: bytes = b"IIGS"):
        self.marker = marker

    @property
    def name(self) -> str:
        return "marker"

    @property
    def priority(self) -> int:
        return 15  # run early — a literal-byte match is authoritative

    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        regions: list[Region] = []
        marker = kwargs.get("marker", self.marker)

        pos = data.find(marker)
        while pos != -1:
            addr = base_address + pos
            if region_map.get_region_at(addr) is None:  # don't reclassify
                regions.append(Region(
                    start=addr,
                    end=addr + len(marker),
                    region_type=RegionType.HEADER,
                    source=RegionSource.PLUGIN,
                    label="marker",
                    metadata={"bytes": marker.hex()},
                ))
            pos = data.find(marker, pos + 1)

        return regions
```

### Registering a detector

There is no external discovery path. Wire a detector in one of two ways:

**In-tree (the built-in pattern).** Add the class to the list in
`DetectionEngine.__init__`:

```python
# romiigs/core/detection_engine.py
self.detectors: list[BaseDetector] = [
    VectorDetector(),
    FillDetector(),
    StringDetector(),
    CodeDetector(),
    TableDetector(),
    PointerDetector(),
    MarkerDetector(),   # ← your detector
]
self.detectors.sort(key=lambda d: d.priority)
```

**Programmatically**, before running detection:

```python
from romiigs.core.detection_engine import DetectionEngine

engine = DetectionEngine(rom.data, base_address=0xFC0000)
engine.detectors.append(MarkerDetector())
engine.detectors.sort(key=lambda d: d.priority)

region_map = engine.run_all()          # runs every detector in priority order
# or target one detector by name:
region_map = engine.run_single("marker")
```

Useful `DetectionEngine` methods (`detection_engine.py`):
`run_all(progress_callback=None, **kwargs)`, `run_single(name, **kwargs)`,
`get_detector(name)`, `get_detector_names()`, `clear_auto_detected()`.

## Patch-format utilities (BPS / IPS)

ROM diffing/patching lives in `romiigs/core/patch_formats.py` as two plain utility
classes — **not** plugins (they carry no base-class inheritance). The GUI's comparison
view (`ui/comparison/diff_view.py`) uses them directly.

```python
from romiigs.core.patch_formats import BPSPatch, IPSPatch

# BPS — supports >16 MB files, CRC32 integrity, variable-length offsets
bps = BPSPatch()
patch  = bps.create_bps_patch(source, target, metadata="")   # -> bytes
target = bps.apply_bps_patch(source, patch)                  # -> bytes

# IPS — classic 24-bit-offset patch format
ips = IPSPatch()
patch    = ips.create_ips_patch(original, modified)          # -> bytes
modified = ips.apply_ips_patch(rom_data, patch_data)         # -> bytes
```

For source compatibility with pre-consolidation imports, the module also exposes the
aliases `BPSExportPlugin = BPSPatch` and `IPSExportPlugin = IPSPatch`. New code should
use `BPSPatch` / `IPSPatch`.

## Working with ROM data (`RomFile`)

Both detectors and patch code operate on a `RomFile` (`romiigs/core/rom_file.py`).
The verified surface is:

```python
from pathlib import Path
from romiigs.core.rom_file import RomFile

rom = RomFile.load(Path("gs.rom"))

data      = rom.data          # bytearray of the whole image
rom_type  = rom.rom_type      # RomType enum (see below)
rom_name  = rom.rom_name      # detected variant name
banks     = rom.banks         # dict[BankId, Bank]

# per-bank access
for bank_id, bank in rom.banks.items():
    bank_bytes = bank.data          # 64 KB (bytes)
    bank_base  = bank.address       # property: bank_id.value << 16  (e.g. 0xFD0000)
    file_off   = bank.offset        # offset of this bank within the file

# address-based byte access (raises on out-of-range)
b     = rom.get_byte(0xFD1234)
chunk = rom.get_bytes(0xFD1234, 16)
rom.set_byte(0xFD1234, 0xEA)        # marks rom.modified = True
```

> **Note.** `RomFile` has **no** `base_address` attribute, and `Bank` exposes its base
> address as the `address` **property** (not `start_address`). Derive a ROM's base from
> its banks or from the ROM size — the low bank is `$FE` for a 128 KB ROM01 and `$FC`
> for a 256 KB ROM (ROM03/ROM04).

`RomType` values (`rom_file.py`): `ROM01` (128 KB), `ROM03` (256 KB), `ROM04` /
`ROM04_PROTO`, `ROM05` and the ROM5 packed variants `ROM05_LITE` / `ROM05_EXTENDED` /
`ROM05_MAX`, plus `CUSTOM` and `INVALID`. (**ROM5** is the generic name for a custom ROM
built after ROM04; `romiigs` reads and packs ROM5 images.)

### 65816 address model

Apple IIGS ROM uses 24-bit addresses:

```
$BBAAAA
 │ │
 │ └── 16-bit offset within bank (0x0000-0xFFFF)
 └──── 8-bit bank number ($FC-$FF for a 256 KB ROM; $FE-$FF for 128 KB ROM01)
```

```python
def split_address(address: int) -> tuple[int, int]:
    """Split a 24-bit address into (bank, offset)."""
    return (address >> 16) & 0xFF, address & 0xFFFF

def make_address(bank: int, offset: int) -> int:
    """Combine bank and offset into a 24-bit address."""
    return (bank << 16) | (offset & 0xFFFF)

# 256 KB ROM (ROM03/ROM04) file-offset → bank mapping:
#   0x00000-0x0FFFF -> Bank $FC        0x20000-0x2FFFF -> Bank $FE
#   0x10000-0x1FFFF -> Bank $FD        0x30000-0x3FFFF -> Bank $FF
```

## Testing an extension

Detectors are ordinary Python objects, so they test without the GUI:

```python
from romiigs.core.region_map import RegionMap, RegionType
from my_detector import MarkerDetector


def test_marker_detector_finds_marker():
    data = b"\x00\x00IIGS\xFF\xFF"
    base = 0xFC0000
    region_map = RegionMap(len(data))

    regions = MarkerDetector().detect(data, base, region_map)

    assert len(regions) == 1
    r = regions[0]
    assert r.start == base + 2
    assert r.region_type == RegionType.HEADER
    assert r.size == 4
```

The repository's `romiigs` test suite lives under `apps/romiigs/tests/`; run it with
`pytest` from the `apps/romiigs` directory.

## Historical note: the former plugin loader

Earlier romiigs revisions shipped a `plugins/` package with a `PluginLoader` that
discovered `*_plugin.py` files, a `PluginRegistry`, an abstract `Plugin` base with
`AnalysisPlugin` / `ViewPlugin` / `ExportPlugin` subclasses, and a `PluginInfo` /
`PluginResult` / `Finding` data model. That infrastructure **was never wired into the
GUI**. During the post-reorg audit it was archived: the only modules with real callers
(the BPS/IPS exporters) were promoted to `romiigs/core/patch_formats.py` as plain
utilities, and the `RegionSource.PLUGIN` authority tier was kept as a reserved slot for
extension-contributed regions.

If you have code that imported `romiigs.plugins.plugin_base` or dropped files into
`~/.romiigs/plugins/`, migrate it to the mechanisms above:

| Old (archived)                       | Current                                             |
|--------------------------------------|-----------------------------------------------------|
| `AnalysisPlugin.analyze()`           | `BaseDetector.detect()` → `list[Region]`            |
| `ExportPlugin` (BPS/IPS)             | `BPSPatch` / `IPSPatch` in `core.patch_formats`     |
| `PluginLoader` / `~/.romiigs/plugins`| in-tree registration on `DetectionEngine.detectors` |
| `Finding` list                       | `Region` list against the `RegionSource` ladder     |
| `ViewPlugin.create_widget()`         | add a widget under `romiigs/ui/widgets/` (in-tree)  |

## See Also

- [AI Setup Guide](AI_SETUP_GUIDE.md) — AI/Ollama annotation configuration.
- [Troubleshooting](TROUBLESHOOTING.md) — common romiigs issues.
- [UI Design](UI_DESIGN.md) — romiigs UI structure and widgets.
- [Toolbox Index](../api/toolbox/INDEX.md) — Apple IIGS toolbox reference.
