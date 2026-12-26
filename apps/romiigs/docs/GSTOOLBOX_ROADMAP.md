# GS Toolbox Documentation & romiigs Integration Roadmap

## Project Overview

`romiigs` is the PySide6 Apple IIGS ROM explorer that ships as one of the
thirteen command-line tools in **Project Rosetta** (canonical version `3.0.0`).
It pairs an interactive GUI with a scriptable CLI and consumes the repository's
owned Markdown reference corpus (toolbox, ROM, hardware, and GS/OS surface
documentation) to turn a raw ROM image into a content-aware, annotatable
development environment.

This roadmap records the systematic documentation and integration of the Apple
IIGS ROM toolbox (Banks `$FC`–`$FF`) into `romiigs`, and tracks the proposed
work that remains. Completed items describe **shipping** behaviour verified
against the live source tree; the "Next Steps" section marks what is **planned**.

### romiigs at a Glance (verified against the live tree)

| Facet | Value |
|-------|-------|
| Role | PySide6 ROM explorer GUI + companion CLI, one of Rosetta v3's 13 CLI tools |
| Source size | ~54,000 Python LOC across 108 modules (`src/romiigs/`) |
| Tests | ~1,270 `def test_` functions across 42 test modules (~16,600 test LOC) |
| Support scripts | ~4,300 LOC (`scripts/`) |
| GUI entry point | `romiigs` (`romiigs.app:main`); alias `romiigs-gui` |
| CLI entry point | `romiigs-cli` (`romiigs.cli.main:main`) |
| CLI subcommands | `info`, `peek`, `slice`, `compare`, `signatures`, `deploy` |
| Standalone CLIs | `romiigs-slice`, `romiigs-compare`, `romiigs-signatures`, `romiigs-deploy` |
| ROM coverage | ROM 01 / ROM 03 / ROM 04 + prototypes (Alpha, BT, PVT92, Tenspeed, Prototype 12) + ROM5 (packer-generated) |
| Runtime corpus | **Only `*.md`** files from `docs/api/toolbox`, `docs/rom`, `docs/hardware`, `docs/api/gsos` |
| AI annotation | Opt-in local **Ollama** assist (`--ai-name` / `--ai-describe` style); requires `pip install ollama` |

### Reference-Corpus Loading (CWD-independent, marker-based)

The reference corpus lives at the **repository root** under `docs/`, not inside
`apps/romiigs/`. Because the package is double-nested
(`apps/romiigs/src/romiigs/`) and source files sit at differing depths
(`core/*.py` vs `ui/widgets/*.py`), the previous fixed
`Path(__file__).parents[N]` parent-counting was off-by-one for some callers and
off-by-two for others, which silently loaded the AI corpus and the docs tab
**empty**. That defect is **fixed**: `core/paths.py` now resolves the root by
walking *up* from the module's own location until it finds the
`docs/api/toolbox` marker directory. Resolution is therefore both depth- and
CWD-independent.

```
core/paths.py resolver (find_repo_root / find_docs_base / find_toolbox_docs)

  Path(__file__)  ──►  walk parents up  ──►  first dir containing
  (this module)        (depth-agnostic)      docs/api/toolbox  ==>  repo root
                                                   │
                          ┌────────────────────────┼────────────────────────┐
                          ▼                         ▼                         ▼
                  docs/api/toolbox/*.md      docs/rom/**/*.md      docs/api/gsos/**/*.md
                  docs/hardware/**/*.md   (ai_docs_loader consumes ONLY *.md)
```

`ai_docs_loader.py` reads `*.md` exclusively (skipping `INDEX.md`); no other
file type is loaded at runtime.

## Completed Work

### Phase 1: ROM Bank Definitions (Complete)

- [x] Per-ROM JSON definitions under `resources/rom_definitions/` (24 files),
      e.g. `rom04.json` (main ROM 04 definition) plus `rom04_bank_fc.json`,
      `rom04_bank_fd.json`, `rom04_bank_fe.json`, `rom04_bank_ff.json`
- [x] Prototype coverage: `rom04_prototype12.json`, `rom03_tenspeed.json`,
      `alpha*.json`, `bt*.json`
- [x] `bank_catalog.json` + `bank_fingerprints.py` for per-bank identification
      (Bank `$FE`/`$FF` fingerprints corrected)

### Phase 2: romiigs Multi-Bank Support (Complete)

- [x] `BankDefinition` class for bank-specific data
- [x] `FunctionDef` class for toolbox functions
- [x] Extended `ComponentDef` with tool numbers and source files
- [x] `load_bank()`, `load_banks_for_rom()`, `get_all_components()`
- [x] `get_component_at_address_all_banks()`, `get_function_by_number()`,
      `get_functions_for_tool()`
- [x] Unit tests for the new functionality

### Phase 3: Core Toolbox Documentation (Complete)

- [x] Tool Locator ($01) - Master dispatcher
- [x] Memory Manager ($02) - Heap management
- [x] QuickDraw ($04) - Graphics engine
- [x] Event Manager ($06) - Input handling
- [x] Sound Manager ($08) - DOC chip control
- [x] Window Manager ($0E) - Window system
- [x] Menu Manager ($0F) - Menu system
- [x] Control Manager ($10) - UI controls
- [x] Dialog Manager ($15) - Dialog boxes
- [x] Note Synthesizer ($19) - Music synthesis
- [x] Note Sequencer ($1A) - Sequence playback

### Phase 4: Complete Toolbox Documentation (Complete)

| Tool | Number | Status |
|------|--------|--------|
| Misc Tools | $03 | Complete |
| Desk Manager | $05 | Complete |
| Scheduler | $07 | Complete |
| ADB Manager | $09 | Complete |
| SANE | $0A | Complete |
| Integer Math | $0B | Complete |
| Text Tools | $0C | Complete |
| LineEdit | $14 | Complete |
| Scrap Manager | $16 | Complete |
| Font Manager | $1B | Complete |
| List Manager | $1C | Complete |

Toolbox reference Markdown now lives at the repo root under
`docs/api/toolbox/` (38 `*.md` files at last count).

### Phase 5: Enhanced romiigs Features (Complete)

1. **Multi-Bank Memory Map View** — all ROM banks in a unified, color-coded
   view; click-to-navigate; hover tooltips for tool number and function count.
2. **Function Browser** — list/search toolbox functions by number or name with
   inline documentation, color-coded by tool.
3. **Source Correlation View** — link ROM addresses to source file locations
   with a side-by-side ROM-hex vs source view and configurable base path.
4. **Tool Dependency Graph** — hierarchical dependency tree, bank filter,
   startup-order calculation.
5. **Hex Editor Enhancements** — hex/ASCII search with wrap-around, match
   highlighting, and undo/redo (`QUndoStack`, `ByteEditCommand` /
   `MultiByteEditCommand`, nibble entry, Ctrl+Z/Ctrl+Y).
6. **UI Dialog Tests** — comparison dialog, signature-validation dialog, and
   build-panel test coverage.
7. **Patch Export** — IPS and BPS export via `core/patch_engine.py`
   (`PatchEngine`, `PatchFormat.IPS`/`.BPS`) with variable-length integer
   encoding, linear delta patches, CRC32 checksums, and verified application.
8. **Comparison-Dialog Patch Export** — Export-Patch action in the ROM
   comparison dialog with IPS/BPS format selection.

### Phase 6: Documentation Quality Improvements (Complete)

Target: all toolbox-tool reference documents at the 5/5 quality bar — **met**.

Quality criteria (applied to every documented tool):
- [x] Historical context and design rationale
- [x] Architecture diagrams (ASCII art)
- [x] Complete function reference with stack-frame diagrams
- [x] Data-structure documentation with memory layouts
- [x] Source-file correlation
- [x] Error-code listing
- [x] 65816 assembly usage examples
- [x] Cross-references
- [x] JSON annotation with `quality_level: 5`

## Technical Debt

1. **Address Verification** — verified via `scripts/verify_rom_components.py`
   (addresses match the ROM 04 binaries).
2. **Size Verification** — corrected: SERIAL (7,174 bytes),
   MONITOR (18,944 bytes).
3. **Function Count** — validated via `scripts/validate_functions.py` (JSON vs
   docs comparison).
4. **Source Paths** — source-file references validated against the reference
   tree.
5. **LST File Parsing** — `core/lst_parser.py` with dual-format support
   (AsmIIgs + MPW), 69 tests.

## Quality Metrics (current)

- **Rosetta v3 gate:** 201/201 serial `ctest` across the whole toolchain
  (`romiigs`'s pytest suite is counted separately, below).
- **romiigs tests:** ~1,270 `def test_` functions across 42 test modules
  (~16,600 test LOC).
- **Source:** ~54,000 lines of Python across 108 modules (`src/romiigs/`);
  ~4,300 LOC of support scripts.
- **Bank definitions:** 24 JSON files (multiple ROM versions) under
  `resources/rom_definitions/`.
- **Toolbox-tool reference docs:** documented at the 5/5 quality bar under
  `docs/api/toolbox/`.
- **Region detectors:** 6 heuristic detectors → 19 `RegionType` values.
- **Auto-comment sources:** 6 types (I/O, toolbox, mode, idiom, pattern, OS
  calls).
- **Hardware register database:** `core/hw_registers.py`, 133 registers exposed
  by `get_all_registers()` (Z8530 SCC, Ensoniq DOC, ADB GLU, VGC, IWM, slot
  I/O, plus IWM virtual state bits).
- **Structure inspector:** 7 built-in Apple IIGS structures (see Phase 7.6).
- **Analysis capabilities:** signature scanning, string/pattern search,
  checksum validation, IPS/BPS patch export, and region detection ship as core
  modules. A formal plugin framework is **planned, not implemented** — see the
  banner in [`PLUGIN_DEVELOPER_GUIDE.md`](PLUGIN_DEVELOPER_GUIDE.md).

---

## Phase 7: Data Region Classification & Auto-Detection (Complete)

Transforms `romiigs` from a viewer that treats every byte as code-or-unknown
into a content-aware environment that classifies every byte. See
[`REGION_DETECTION.md`](REGION_DETECTION.md) for the full design.

### 7.1 Region Classification Data Model
- [x] `RegionMap` with sorted storage, overlap resolution, and a priority system
- [x] **19** `RegionType` values: `UNKNOWN`, `CODE`, `DATA_BYTE/WORD/LONG/DWORD`,
      `STRING_ASCII/HIGH/PASCAL/C`, `TABLE_JUMP/DISPATCH/DATA`, `POINTER`,
      `POINTER_TABLE`, `STRUCTURE`, `FILL`, `HEADER`, `VECTOR`
- [x] **7** `RegionSource` priority levels (higher wins):
      `AUTO_DETECTED=10` < `PLUGIN=20` < `ANNOTATION=30` < `JSON_DEFINITION=40`
      < `AI_ANNOTATION=45` < `LISTING_FILE=50` < `USER_OVERRIDE=60`
- [x] JSON serialization / deserialization

### 7.2 Auto-Detection Engine
- [x] `DetectionEngine` runs 6 detectors in ascending-priority order
- [x] Detector pipeline (priority = run order; lower runs first):

```
  priority 10  VectorDetector   65816 CPU interrupt/reset vectors (authoritative)
  priority 20  FillDetector     identical byte runs ($00, $FF, $EA)
  priority 30  StringDetector   ASCII / high-ASCII / Pascal / C strings
  priority 40  CodeDetector     recursive descent from entry points
  priority 60  TableDetector    16- and 24-bit address tables (diversity-filtered)
  priority 70  PointerDetector  isolated pointers into already-known regions
```

- [x] Auto-extraction of entry points from pre-populated `CODE` regions
- [x] Boundary-aware scanning (detectors respect already-classified regions)

### 7.3 Region-Aware Disassembly
- [x] Disassembler emits `DC.B`/`DC.W`/`DC.L`/`DS.B` for non-code regions
- [x] `is_data` and `data_directive` fields on `DisasmLine`
- [x] `set_region_map()` wires a region map into the disassembler

### 7.4 Region Map Persistence
- [x] `RegionStorage` — JSON save/load keyed by ROM MD5 checksum
- [x] `RegionLoader` — populate from ROM/bank definitions, listings, annotations
- [x] Auto-loads saved maps on ROM open; pre-populates from definitions otherwise

### 7.5 View Dispatch & UI Integration
- [x] Region-aware view switching (auto Hex vs Disassembly by region type)
- [x] Status bar shows region type, label, and source at the cursor
- [x] Tools menu: Detect Regions (Ctrl+R), Save/Load Region Map
- [x] View menu: Toggle Region Overlay (Ctrl+Shift+R)

### 7.6 Structure Inspector
- [x] `StructureInspectorWidget` — interactive structure viewer (`structure_defs.py`)
- [x] 7 built-in structures: `ToolDispatchEntry`, `InterruptVectorEntry`,
      `EventRecord`, `WindowRecord`, `ControlRecord`, `SmartPortDIB`,
      `MemoryBlock`
- [x] Field validation, bit-field decoding, pointer navigation
- [x] `RegionLegendWidget` — colour-swatch legend with per-type counts

### 7.7 Region Map Visualization
- [x] Semi-transparent colour overlay on the memory-map widget
- [x] 19 region-type colours (CODE=blue, DATA=green, STRING=yellow,
      TABLE=orange, FILL=gray, VECTOR=red, …)
- [x] Toggle via the View menu

### 7.8 ROM Variants & Detection
- [x] Region detection runs through `DetectionEngine` + `core/detectors/`
      (`BaseDetector` + 6 subclasses)
- [x] `RomVariant` enum (`rom_definitions.py`): `ROM_00`, `ROM_01`, `ROM_03`,
      `ROM_03_TENSPEED`, `ROM_04_MARK_TWAIN`, `ROM_04_PROTO12`, `ROM_04_TWGS`,
      `ROM_ALPHA`, `ROM_BT`, `ROM_PVT92`, `ROM_CUSTOM`, `ROM_05`, `ROM_05_LITE`,
      `ROM_05_EXTENDED`, `ROM_05_MAX`
- [x] `detect_rom_type()` prefers the **most-specific** match — scoring by
      bank-checksum corroboration, then longest signature-byte run, then count
      of signatures matched — so a 1-byte prototype signature never shadows a
      longer, bank-corroborated definition
- [x] Integration tests (pipeline, persistence, user overrides, structures)

### 7.9 User Region Classification
- [x] Right-click context menu in Hex view (selection-aware range)
- [x] Right-click context menu in Disassembly view (instruction-scoped)
- [x] Mark as Code/Data/String/Fill/Table/Pointer/Structure
- [x] Set-Label and Clear-Classification actions
- [x] `USER_OVERRIDE` regions are never overwritten by auto-detection

---

## Phase 8: Next Steps (Proposed)

Potential future work, organized by area. Items marked **Complete** already
ship; the rest are planned.

### 8A. Annotation Integration

| Item | Priority | Status |
|------|----------|--------|
| MD Parser for Annotations | High | Parse `docs/api/toolbox` `*.md` for function docs / data structures / error codes to overlay on disassembly |
| Annotation Overlay on Disasm | High | Inline doc comments from MD alongside disassembled instructions |
| Documentation Viewer Panel | Medium | Side panel showing relevant `*.md` for the current address/component |

### 8B. Analysis Tools

| Item | Status |
|------|--------|
| Hardware Register Decoder | ✓ **Complete** — `hw_registers.py` (133 registers), auto-comments in the disassembler |
| Toolbox Call Decoder | ✓ **Complete** — `toolbox_reference.py` with auto-comments |
| LST File Parser | ✓ **Complete** — `lst_parser.py` with 69 tests |
| Auto-Comment System | ✓ **Complete** — 6 auto-comment types (I/O, toolbox, mode, idiom, pattern, OS) |
| Cross-Reference Builder | Planned — call graph from JSR/JSL/JMP targets |
| Call Graph Visualization | Planned — interactive intra/inter-component call graph |

### 8C. Advanced Features

| Item | Status |
|------|--------|
| Annotated Disassembly Export | ✓ **Complete** — File ▸ Export Disassembly (Ctrl+E) with region-aware `DC.x` directives |
| Instruction Pattern Search | Planned — search disassembly by instruction pattern (e.g. `JSL $E1xxxx`) |
| User Bookmarks/Annotations | Planned — persistent per-ROM bookmarks and comments |
| Plugin Framework + Developer Guide | Planned — the `romiigs.plugins` package is a design spec only; see the banner in [`PLUGIN_DEVELOPER_GUIDE.md`](PLUGIN_DEVELOPER_GUIDE.md) |

### 8D. Code Quality & Infrastructure

| Item | Status |
|------|--------|
| Logging Infrastructure | ✓ **Complete** — Python logging initialized across core/UI |
| Refactor `hex_view.py` | Planned — split search/edit/render |
| Refactor `main_window.py` | Planned — extract view/menu management |
| GUI Integration Tests | Planned — end-to-end load→navigate→edit→save |

### 8E. Rosetta Toolchain Integration

| Item | Status |
|------|--------|
| Round-Trip Validation | Planned — assemble source → compare to ROM → navigate diffs |
| Build Error Navigation | Planned — click build error → jump to `file:line` |
| Component Extraction | Planned — extract a ROM component to a standalone binary |
| Patch Workflow | Planned — edit ROM → generate patch → apply to clean ROM → verify |

### 8F. Next-Generation ROM Development Support

| Item | Status |
|------|--------|
| Custom ROM Variant Workflow | Planned — author/edit next-generation ROM firmware (ROM5 family) |
| Bank Layout Editor | In progress — `ui/widgets/bank_layout_editor.py` |
| Build-from-Source Integration | Planned — assemble 65816 source directly into banks with symbol resolution |

### Recommended Starting Order

1. **MD Parser + Annotation Overlay** (8A) — leverages the 5/5 documentation investment
2. **Cross-Reference Builder** (8B) — high-value analysis capability
3. **Round-Trip Validation** (8E) — the key Rosetta integration feature
4. **Next-Gen ROM Workflow** (8F) — enables hobby ROM development

## Contributing

To add documentation for a toolbox tool:

1. Create `docs/api/toolbox/TOOLNAME.md` (repo root) following the existing template
2. Include: overview table with addresses and source files, complete function
   reference, data structures, error codes, source correlation, a usage example,
   and a JSON annotation block
3. Update the toolbox `INDEX.md`
4. Add tests for any new `romiigs` functionality

## Companion Documentation

- [`README.md`](README.md) — romiigs overview and usage
- [`REGION_DETECTION.md`](REGION_DETECTION.md) — region-classification design
- [`DATA_STRUCTURES.md`](DATA_STRUCTURES.md) — structure-inspector definitions
- [`AI_SETUP_GUIDE.md`](AI_SETUP_GUIDE.md) — opt-in Ollama annotation setup
- [`PLUGIN_DEVELOPER_GUIDE.md`](PLUGIN_DEVELOPER_GUIDE.md) — proposed plugin framework (aspirational)
- [`REFERENCE_QUALITY_SPEC.md`](REFERENCE_QUALITY_SPEC.md) — the 5/5 documentation bar
- [`TROUBLESHOOTING.md`](TROUBLESHOOTING.md) — common issues

## References

- Apple IIGS Toolbox Reference (Apple Computer)
- Apple IIGS Hardware Reference
- Owned toolbox reference corpus: `docs/api/toolbox/` (repo root)
- ROM 04 prototype binary (internal validation asset)

---
*Last Updated: 2026-07-14*
