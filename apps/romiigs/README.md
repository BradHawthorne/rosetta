# romiigs

Apple IIGS ROM Explorer — a cross-platform PySide6 GUI (plus a companion CLI)
for ROM archaeology, disassembly, editing, and validation. Part of the Rosetta
toolchain.

## Current Status

| Metric | Value |
|--------|-------|
| Application source | ~54,000 lines across 108 Python files (`src/romiigs/`) |
| Test code | ~16,600 lines; **1,260+ `def test_` functions across 42 test modules** |
| Test gate | two ctest targets — fast `romiigs_core` (`-m "not gui and not ollama"`) and opt-in slow `romiigs_gui` (`-m "gui and not ollama"`, labeled `slow`); Ollama-marked tests auto-skip when no local Ollama is reachable |
| Region detection | 6 heuristic detectors (`BaseDetector` subclasses) → 19 `RegionType` classes |
| Known data structures | 7 built-in Apple IIGS record structures |
| ROM banks | FC–FF (256 KB ROMs) / FE–FF (128 KB ROMs) |
| Toolbox reference | 38 top-level toolbox component references (96 Markdown files incl. sub-pages), loaded from the repo-root corpus |
| AI annotation | opt-in Ollama (`[ai]` extra); model configurable (default `gemini-3-flash-preview:cloud`) |
| Plugin framework | *designed, not yet implemented* — see note below |

> Counts are measured from the live tree; the Rosetta toolchain as a whole ships
> **13 CLI tools + 4 libraries** and gates **201/201 serial ctest** (romiigs
> contributes the two Python gates above). romiigs is not versioned
> independently of the toolchain.

## Features

### Region Classification & Auto-Detection
- **Automatic region classification** — every byte is classified into one of 19
  `RegionType` classes (code, byte/word/long/dword data, ASCII/high/Pascal/C
  strings, jump/dispatch/data tables, pointers, pointer tables, structures,
  fill, header, vector, unknown).
- **6 heuristic detectors** (`core/detectors/`): Vector, Fill, String, Code,
  Table, Pointer — each a `BaseDetector` subclass, orchestrated by
  `core/detection_engine.py`.
- **Priority system** — sources are layered by precedence:
  `USER_OVERRIDE > LISTING_FILE > AI_ANNOTATION > JSON_DEFINITION > ANNOTATION >
  PLUGIN > AUTO_DETECTED` (the `PLUGIN` level is reserved for the planned
  framework).
- **Region map persistence** — save/load per ROM checksum
  (`core/region_storage.py`).
- **Listing-file import** — load `.lst` files (`core/lst_parser.py`) to seed
  CODE regions and symbols.

### Hex Editor
- Traditional hex view with ASCII sidebar and virtual scrolling
- Region-aware background coloring
- Rich tooltips: entry points, hardware registers, data structures
- Search, hex editing with undo/redo
- Right-click context menu for region classification

### 65816 Disassembly View
- Live disassembly with automatic symbol resolution (pure-Python 65816 decoder
  in `core/disasm.py` — no external disassembler dependency)
- M/X flag tracking for accurate operand sizing
- Region-aware output with data directives for non-code regions
- Branch target highlighting with click-to-follow
- Export disassembly to `.asm` files
- **Automatic comment generation**:
  - I/O register identification ($C000–$C0FF with authoritative names)
  - Toolbox call detection (`LDX #$xxxx` / `JSL $E10000` pattern)
  - GS/OS and ProDOS 16 call detection
  - Processor mode comments (REP/SEP flag changes)
  - Common idiom detection (PHB/PHK/PLB, CLC/XCE, etc.)
  - Branch context (loop vs skip annotations)
  - Register value tracking for store context

### AI-Assisted Annotation (opt-in)
- LLM-powered comment generation via **Ollama** — an **optional** dependency
  (`pip install romiigs[ai]`); the tool runs fully without it.
- The model string is configurable (`core/ai_annotation.py`); the current
  default targets an Ollama cloud model (`gemini-3-flash-preview:cloud`).
- Function-aware chunking at RTS/RTL/RTI boundaries
- A semantic validator (`core/ai_semantic_validator.py`) surfaces hallucinated
  addresses/symbols before they are accepted
- Accept/edit/reject review workflow; annotations persist per ROM checksum

### Cross-Reference Analysis
- Automatic JSR/JSL/JMP target tracking (`core/xref.py`)
- Call graph generation
- References to/from any address

### Memory Map Visualization
- Interactive zoomable memory map for all ROM banks
- Color-coded components with region-type overlay
- Region legend with per-type byte counts

### Structure Inspector
- Interactive data-structure viewer
- 7 built-in Apple IIGS record structures (`core/structure_defs.py`):
  ToolDispatchEntry, InterruptVectorEntry, EventRecord, WindowRecord,
  ControlRecord, SmartPortDIB, MemoryBlock
- Auto-triggered when navigating to STRUCTURE regions

### ROM Comparison / Diff
- Side-by-side or unified diff view (`core/diff_engine.py`)
- Component-aware diffing
- IPS and BPS patch export (`core/patch_engine.py` / `core/patch_formats.py`)

### ROM Packer (ROM5)
- `core/rom_packer.py` builds hobbyist **ROM5** images: it packs toolbox
  functionality into a target size (128 KB "lite" or 256 KB "standard") with a
  tiered placement plan and a dispatcher fallback that preserves ROM-type
  detection. Reached from the GUI (Ctrl+0).

### Plugin System (planned — not yet implemented)
- A plugin framework is **designed but not yet built**: there is no
  `romiigs.plugins` package in the source tree today. See
  [docs/PLUGIN_DEVELOPER_GUIDE.md](docs/PLUGIN_DEVELOPER_GUIDE.md) for the
  proposed (aspirational) architecture.
- The capabilities sometimes described as "built-in plugins" (signature
  scanning, string finding, checksum validation, IPS/BPS export, region
  detection) currently ship **directly in the core**, not as plugins —
  e.g. IPS/BPS via `core/patch_engine.py`, region detection via
  `core/detection_engine.py` + `core/detectors/`.

## CLI Tools

`romiigs` is the GUI entry point (`romiigs.app:main`). A unified CLI
(`romiigs-cli`) plus standalone helper commands are also installed:

```bash
# Unified CLI — subcommands: info | peek | slice | compare | signatures | deploy
romiigs-cli info   ROM03.bin --bank-order-report
romiigs-cli peek   ROM03.bin 00:FAE0 --cpu-mirror --length 0x40
romiigs-cli slice  ROM4.bin --all --output-dir extracted/
romiigs-cli compare original.bin modified.bin --base-addr 0xFF0000
romiigs-cli signatures bank_FF.bin

# Standalone helpers (same functionality, individual entry points)
romiigs-slice      ROM4.bin --all --output-dir extracted/
romiigs-compare    original.bin modified.bin --base-addr 0xFF0000
romiigs-signatures bank_FF.bin
romiigs-deploy     ...
```

Entry points (from `pyproject.toml`): `romiigs` (GUI), `romiigs-cli`,
`romiigs-slice`, `romiigs-compare`, `romiigs-signatures`, `romiigs-deploy`,
and `romiigs-gui` (GUI alias).

## Installation

### From PyPI (when published)

```bash
pip install romiigs
```

### Development Installation

```bash
git clone https://github.com/BradHawthorne/rosetta.git
cd rosetta/apps/romiigs
pip install -e ".[dev]"     # add [ai] for Ollama, or [all] for dev+ai
```

## Usage

### Launch the GUI

```bash
romiigs
# or
romiigs path/to/rom.bin
# from a source checkout, without installing:
python run.py
```

### Keyboard Shortcuts (selection)

| Shortcut | Action |
|----------|--------|
| Ctrl+O | Open ROM file |
| Ctrl+S | Save ROM |
| Ctrl+E | Export Disassembly |
| Ctrl+G | Go to address |
| Ctrl+R | Detect Regions |
| Ctrl+Shift+R | Toggle Region Overlay |
| Ctrl+T | Toggle light/dark theme |
| Ctrl+Z / Ctrl+Y | Undo / Redo |
| Ctrl+Shift+A | AI Annotate Selection |
| Ctrl+1 … Ctrl+9 | Switch view (map, hex, disasm, source, dashboard, pipeline, call graph, source-view, AI) |
| Ctrl+0 | ROM Packer |
| Ctrl+B | Build (toolchain integration) |
| F1 | Docs tab |
| F3 / Shift+F3 | Find Next / Previous |

## Supported ROM Formats

`core/rom_definitions.py` identifies ROMs by size + byte signatures, preferring
the **most-specific** definition (bank-checksum corroboration → longest
signature match → most signatures), so byte-adjacent variants (e.g. ROM 03 vs
its Tenspeed prototype) resolve correctly.

| ROM Type | Size | Banks | Description |
|----------|------|-------|-------------|
| ROM 01 | 128 KB | FE, FF | Original Apple IIGS ROM |
| ROM 03 | 256 KB | FC–FF | Enhanced ROM with bug fixes |
| ROM 04 | 256 KB | FC–FF | Unreleased prototype ROM |
| Prototypes | 128/256 KB | varies | Alpha, ROM 03 "Tenspeed", ROM 04 prototype variants (recognized by signature) |
| ROM 05 | 128/256 KB | packer-defined | Custom hobbyist ROM produced by the ROM Packer (§ ROM Packer) |

ROM 05 is Rosetta's generic public name for any custom ROM built after ROM 04;
`romiigs` both detects and generates it.

## Project Structure

```
apps/romiigs/
├── src/romiigs/
│   ├── app.py             # GUI entry point (romiigs.app:main)
│   ├── core/              # ROM handling, disassembly, detection, AI, packing
│   │   ├── detectors/     # 6 BaseDetector subclasses (region auto-detection)
│   │   ├── paths.py       # marker-based repo-root / docs resolver (see below)
│   │   ├── disasm.py      # pure-Python 65816 disassembler + auto-comments
│   │   ├── detection_engine.py  # region auto-detection orchestrator
│   │   ├── rom_definitions.py   # ROM identification (most-specific match)
│   │   ├── rom_packer.py        # ROM5 image builder
│   │   ├── patch_engine.py      # IPS / BPS export
│   │   ├── hw_registers.py      # authoritative I/O register database
│   │   ├── ai_annotation.py     # opt-in Ollama annotation
│   │   ├── structure_defs.py    # 7 built-in IIGS record structures
│   │   └── xref.py              # cross-reference analysis
│   ├── cli/               # command-line entry points (romiigs-cli + helpers)
│   ├── toolchain/         # Rosetta build/signature integration
│   └── ui/                # PySide6 GUI (editor/, memory_map/, comparison/, widgets/)
├── tests/                 # ~1,260 tests across 42 modules
├── scripts/               # owner-side/maintenance scripts (not shipped runtime)
├── resources/
│   ├── rom_definitions/   # per-ROM/-bank definition JSONs (runtime-loaded config)
│   └── extracted_symbols/ # build-time reference JSONs — NOT loaded at runtime
└── docs/                  # app-local design / how-to docs (Markdown)
```

### Reference corpus & CWD-independent path resolution

The **reference/documentation corpus lives at the repo root, not inside the
package.** The Docs tab and the AI annotator load it as **Markdown only** —
they never read the `extracted_symbols` JSONs at runtime. Paths are resolved
CWD-independently by `core/paths.py`, which walks **up** from the module's own
location until it finds the `docs/api/toolbox` marker directory (`find_repo_root`
→ `find_docs_base` → `find_toolbox_docs`). This marker-based resolver replaced an
earlier fixed parent-count scheme that was off-by-one for some callers and left
the corpus empty when launched from source.

```
core/paths.py  (marker-based, CWD-independent)
  find_repo_root(start = __file__)
     └─ walk UP until a directory contains  docs/api/toolbox/   ← marker
            │
            ▼
     <repo root>/docs/
        ├─ api/toolbox/*.md   toolbox component reference
        ├─ api/gsos/**/*.md   GS/OS reference
        ├─ rom/*.md           ROM memory map / boot / tool numbering
        ├─ hardware/**/*.md    I/O registers, soft switches
        └─ reference/*.md      misc IIGS reference
                 │  (Markdown only, consumed at runtime)
                 ▼
        Docs tab  +  AI-annotator context
```

Because the corpus lives above the package, **romiigs is meant to be run from
source** — an editable install (`pip install -e .`) or the launcher
(`python run.py`). A plain wheel is **not self-contained**: it bundles the
app-local `resources/` (via a `force-include` in `pyproject.toml`) but not the
repo-root docs corpus.

## Requirements

- Python 3.10+
- PySide6 6.6+ (with PySide6-Addons)

### Optional Dependencies

```bash
pip install romiigs[ai]    # Ollama AI annotation support
pip install romiigs[dev]   # Development tools (pytest, pytest-qt, black, ruff)
pip install romiigs[all]   # dev + ai
```

## Development

```bash
# Run tests (fast, non-GUI)
pytest tests/ -m "not gui and not ollama"

# Full suite (adds the slow offscreen-Qt GUI tests)
pytest tests/

# Code style
ruff check src/ tests/
black src/ tests/
```

## Related Projects

- [Rosetta Toolchain](https://github.com/BradHawthorne/rosetta) — 65816
  development toolchain: assembler (`asmiigs`), linker (`linkiigs`), C and Pascal
  compilers (`cciigs`, `pciigs`), resource compiler (`reziigs`), disk tool
  (`diskiigs`), CIDAR source-recovery engine (`deasmiigs`), emulator
  (`runiigs`), and the unified `rosetta` CLI.

## License

MIT License — see the repository `LICENSE` file for details.
