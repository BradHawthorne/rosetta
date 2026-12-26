# GSToolbox Documentation & romiigs Integration Roadmap

## Project Overview

This roadmap outlines the systematic documentation and integration of Apple IIGS ROM 04 prototype toolbox components into the romiigs utility, ensuring quality parity with the existing Bank $FF firmware documentation.

## Completed Work

### Phase 1: ROM Bank Definitions (Complete)

- [x] Created `rom04.json` - Main ROM definition
- [x] Created `rom04_bank_fe.json` - Bank $FE (Toolbox Core)
- [x] Created `rom04_bank_fc.json` - Bank $FC (System Managers)
- [x] Created `rom04_bank_fd.json` - Bank $FD (UI Managers)

### Phase 2: romiigs Multi-Bank Support (Complete)

- [x] Added `BankDefinition` class for bank-specific data
- [x] Added `FunctionDef` class for toolbox functions
- [x] Extended `ComponentDef` with tool numbers and source files
- [x] Implemented `load_bank()` method
- [x] Implemented `load_banks_for_rom()` method
- [x] Implemented `get_all_components()` method
- [x] Implemented `get_component_at_address_all_banks()` method
- [x] Implemented `get_function_by_number()` method
- [x] Implemented `get_functions_for_tool()` method
- [x] Added 22 unit tests for new functionality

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

## Completed Phases (continued)

### Phase 4: Complete Toolbox Documentation ✓ **Complete**

All toolbox documentation completed:

| Tool | Number | Priority | Status |
|------|--------|----------|--------|
| Misc Tools | $03 | High | **Complete** |
| Desk Manager | $05 | Medium | **Complete** |
| Scheduler | $07 | Medium | **Complete** |
| ADB Manager | $09 | Medium | **Complete** |
| SANE | $0A | Low | **Complete** |
| Integer Math | $0B | Low | **Complete** |
| Text Tools | $0C | Medium | **Complete** |
| LineEdit | $14 | Medium | **Complete** |
| Scrap Manager | $16 | Low | **Complete** |
| Font Manager | $1B | Medium | **Complete** |
| List Manager | $1C | Low | **Complete** |

### Phase 5: Enhanced romiigs Features ✓ **Complete**

1. **Multi-Bank Memory Map View** ✓ **Complete**
   - [x] Display all four ROM banks ($FC-$FF) in unified view
   - [x] Color-coded components across banks (uses bank definitions)
   - [x] Click to navigate to component address
   - [x] Hover tooltips show tool number and function count
   - [x] 15 unit tests added

2. **Function Browser** ✓ **Complete**
   - [x] List all toolbox functions by tool number
   - [x] Search by function name or number
   - [x] Show function documentation inline
   - [x] Color-coded by tool
   - [x] 14 unit tests added

3. **Source Correlation View** ✓ **Complete**
   - [x] Link ROM addresses to source file locations
   - [x] Side-by-side ROM hex vs source view
   - [x] Component selector with source file mapping
   - [x] Configurable source base path

4. **Tool Dependency Graph** ✓ **Complete**
   - [x] Visual dependency tree with hierarchical layout
   - [x] Color-coded by ROM bank
   - [x] Interactive nodes with details panel
   - [x] Bank filter support
   - [x] Startup order calculation
   - [x] 19 unit tests added

5. **Hex Editor Enhancements** ✓ **Complete**
   - [x] Search functionality (hex pattern, ASCII text)
   - [x] Case-sensitive/insensitive ASCII search
   - [x] Find next/previous navigation with wrap-around
   - [x] Visual highlighting of search matches
   - [x] HexSearchBar widget with mode selector
   - [x] Undo/redo support via QUndoStack
   - [x] ByteEditCommand and MultiByteEditCommand classes
   - [x] Keyboard-based hex editing (nibble entry)
   - [x] Ctrl+Z/Ctrl+Y keyboard shortcuts
   - [x] 42 unit tests added (search + undo)

6. **UI Dialog Tests** ✓ **Complete**
   - [x] RomComparisonDialog tests (27 tests)
   - [x] SignatureValidationDialog tests (16 tests)
   - [x] BuildPanel tests (24 tests)
   - [x] Integration tests for dialog workflows

7. **BPS Patch Export Plugin** ✓ **Complete**
   - [x] Variable-length integer encoding/decoding
   - [x] Linear delta patch generation
   - [x] CRC32 checksums for source, target, and patch
   - [x] Metadata embedding support
   - [x] Patch application with verification
   - [x] 11 unit tests added

8. **Comparison Dialog Patch Export** ✓ **Complete**
   - [x] Export Patch button in RomComparisonDialog
   - [x] Format selection (IPS or BPS)
   - [x] Integration with plugin infrastructure
   - [x] 2 unit tests added

### Phase 6: Documentation Quality Improvements ✓ **Complete**

Target: All documentation at 5/5 quality level - **ACHIEVED**

Quality criteria (all met for all 21 tools):
- [x] Historical context explaining "why" and design rationale
- [x] Architecture diagrams with ASCII art
- [x] Complete function reference with stack frame diagrams
- [x] Data structure documentation with memory layouts
- [x] Source file correlation
- [x] Error code listing
- [x] Comprehensive usage examples in 65816 assembly
- [x] Cross-references
- [x] JSON annotation with quality_level: 5

## Technical Debt

1. **Address Verification** - ✓ Verified via `scripts/verify_rom_components.py` (all addresses match ROM4 binaries)
2. **Size Verification** - ✓ Verified and corrected: SERIAL (7174 bytes), MONITOR (18944 bytes)
3. **Function Count** - ✓ Validated via `scripts/validate_functions.py` (JSON vs docs comparison)
4. **Source Paths** - ✓ Verified all 82 source file references exist in GSToolbox
5. **LST File Parsing** - ✓ Implemented in `core/lst_parser.py` with dual-format support (AsmIIgs v2.0.0 + MPW v1.2), 69 tests

## Completed Timeline

| Phase | Description | Status |
|-------|-------------|--------|
| 1 | ROM Bank Definitions | Complete |
| 2 | Multi-Bank Support | Complete |
| 3 | Core Documentation | Complete |
| 4 | Complete Documentation | **100%** |
| 5 | Enhanced Features | **100%** (8 of 8 features done) |
| 6 | Quality Improvements | **100%** (21/21 tools at 5/5) |
| 7 | Data Region Classification | **100%** (9 of 9 sub-phases done) |

## Quality Metrics

Current status:
- Bank definitions: 15+ JSON files (multiple ROM versions)
- Core tools documented: 21/21 (100%) - ALL TOOLS COMPLETE
- Test coverage: **1,126 tests passing** (exceeds target)
- Documentation quality average: **5.0/5** - ALL TOOLS AT 5/5
- Source code: ~53,300 lines Python (119 modules), ~14,300 lines tests (33 files), 0 FIXME/HACK comments
- Region detectors: 6 heuristic detectors with integration tests
- Auto-comment sources: 6 types (I/O, toolbox, mode, idiom, pattern, OS calls)
- Known structures: 7 built-in Apple IIGS data structures
- Built-in plugins: 6 (signature scanner, string finder, checksum validator, IPS/BPS export, region detector)

Target:
- All tools documented ✓
- All docs at 5/5 quality ✓
- 150+ tests ✓ (1,126 achieved)

---

## Phase 7: Data Region Classification & Auto-Detection ✓ **Complete**

Transforms romiigs from a viewer that treats everything as either code or unknown bytes into a content-aware ROM development environment that automatically classifies every byte.

### 7.1 Region Classification Data Model ✓ **Complete**
- [x] `RegionMap` with sorted region storage, overlap resolution, priority system
- [x] 19 `RegionType` values (CODE, DATA_BYTE/WORD/LONG, STRING_ASCII/HIGH/PASCAL/C, TABLE_JUMP/DISPATCH/DATA, POINTER, FILL, VECTOR, STRUCTURE, etc.)
- [x] 6 `RegionSource` priority levels (USER_OVERRIDE=60 > LISTING_FILE=50 > JSON_DEFINITION=40 > ANNOTATION=30 > PLUGIN=20 > AUTO_DETECTED=10)
- [x] Serialization/deserialization to JSON

### 7.2 Auto-Detection Engine ✓ **Complete**
- [x] `DetectionEngine` orchestrator running 6 detectors in priority order
- [x] `VectorDetector` (priority 10) — 65816 CPU interrupt vectors
- [x] `FillDetector` (priority 20) — identical byte runs ($00, $FF, $EA)
- [x] `StringDetector` (priority 30) — ASCII, high-ASCII, Pascal, C strings
- [x] `CodeDetector` (priority 40) — recursive descent from entry points
- [x] `TableDetector` (priority 60) — 16-bit and 24-bit address tables with diversity filtering
- [x] `PointerDetector` (priority 70) — isolated pointers to known regions
- [x] Auto-extraction of entry points from pre-populated CODE regions
- [x] Boundary-aware scanning (detectors respect already-classified regions)

### 7.3 Region-Aware Disassembly ✓ **Complete**
- [x] Disassembler emits `DC.B`/`DC.W`/`DC.L`/`DS.B` data directives for non-code regions
- [x] `is_data` and `data_directive` fields on `DisasmLine`
- [x] `set_region_map()` method to wire region map into disassembler

### 7.4 Region Map Persistence ✓ **Complete**
- [x] `RegionStorage` — JSON save/load keyed by ROM MD5 checksum
- [x] `RegionLoader` — populate from ROM definitions, bank definitions, listings, annotations
- [x] Auto-loads saved maps on ROM open, pre-populates from definitions if no saved map

### 7.5 View Dispatch & UI Integration ✓ **Complete**
- [x] Region-aware view switching (auto-switch to Hex or Disassembly based on region type)
- [x] Status bar shows region type, label, and source at cursor position
- [x] Tools menu: Detect Regions (Ctrl+R), Save/Load Region Map
- [x] View menu: Toggle Region Overlay (Ctrl+Shift+R)

### 7.6 Structure Inspector ✓ **Complete**
- [x] `StructureInspectorWidget` — interactive data structure viewer
- [x] 7 built-in structures: ToolDispatchEntry, InterruptVectorEntry, EventRecord, WindowRecord, ControlRecord, SmartPortDIB, MemoryBlock
- [x] Field validation, bit-field decoding, pointer navigation
- [x] `RegionLegendWidget` — color swatch legend with per-type counts

### 7.7 Region Map Visualization ✓ **Complete**
- [x] Semi-transparent colour overlay on memory map widget
- [x] 19 region type colours (CODE=blue, DATA=green, STRING=yellow, TABLE=orange, FILL=gray, VECTOR=red, etc.)
- [x] Toggle via View menu

### 7.8 Plugin Integration & ROM Variants ✓ **Complete**
- [x] `RegionDetectorPlugin` wrapping DetectionEngine as standard AnalysisPlugin
- [x] `RomVariant` enum (ROM_01, ROM_03, ROM_04_PROTOTYPE, ROM_04_TWGS, ROM_CUSTOM)
- [x] 12 integration tests (pipeline, persistence, user overrides, structures)

### 7.9 User Region Classification ✓ **Complete**
- [x] Right-click context menu in Hex view (selection-aware range)
- [x] Right-click context menu in Disassembly view (instruction-scoped)
- [x] Mark as Code/Data/String/Fill/Table/Pointer/Structure
- [x] Set Label and Clear Classification actions
- [x] USER_OVERRIDE regions never overwritten by auto-detection

---

## Phase 8: Next Steps (Proposed)

The following items represent potential future work areas, organized by priority and impact.

### 8A. Annotation Integration

| Item | Priority | Complexity | Description |
|------|----------|------------|-------------|
| MD Parser for Annotations | High | Medium | Parse toolbox .md files to extract function docs, data structures, and error codes for overlay on disassembly views |
| Annotation Overlay on Disasm | High | Medium | Show inline doc comments from MD files alongside disassembled instructions |
| Documentation Viewer Panel | Medium | Low | Side panel to display relevant .md documentation for the current address/component |

### 8B. Analysis Tools

| Item | Priority | Complexity | Description |
|------|----------|------------|-------------|
| Cross-Reference Builder | High | High | Build call graph from disassembly (JSR/JSL/JMP targets), track who-calls-whom |
| Call Graph Visualization | Medium | Medium | Interactive graph showing function call relationships within and across components |
| Hardware Register Decoder | — | — | ~~Decode Z8530 SCC, Ensoniq DOC, ADB GLU, VGC, IWM register addresses~~ ✓ **Complete** — `hw_registers.py` with 147 registers, auto-comments in disassembler |
| Toolbox Call Decoder | — | — | ~~Decode LDX/JSL $E10000 toolbox calls~~ ✓ **Complete** — `toolbox_reference.py` with auto-comments |
| LST File Parser | — | — | ~~Parse asmiigs .lst files for symbol resolution~~ ✓ **Complete** — `lst_parser.py` with 69 tests |
| Auto-Comment System | — | — | ✓ **Complete** — 6 auto-comment types (I/O, toolbox, mode, idiom, pattern, OS) with 42 unit tests |

### 8C. Advanced Features

| Item | Priority | Complexity | Description |
|------|----------|------------|-------------|
| Instruction Pattern Search | Low | Medium | Search disassembly by instruction pattern (e.g., "JSL $E1xxxx") |
| User Bookmarks/Annotations | Low | Low | Persistent user-added bookmarks and comments saved per ROM |
| Annotated Disassembly Export | — | — | ~~Export component as annotated .asm file~~ ✓ **Complete** — File > Export Disassembly (Ctrl+E) with region-aware DC.x directives |
| Plugin Developer Guide | Low | Low | Documentation for creating custom plugins |

### 8D. Code Quality & Infrastructure

| Item | Priority | Complexity | Description |
|------|----------|------------|-------------|
| Logging Infrastructure | Medium | Low | Add Python logging to core and UI modules for diagnostics |
| Refactor hex_view.py | Low | Medium | Split large file into smaller focused components (search, edit, render) |
| Refactor main_window.py | Low | Medium | Extract view management, menu setup into separate modules |
| GUI Integration Tests | Low | High | End-to-end tests for full workflows (load ROM → navigate → edit → save) |

### 8E. Rosetta Toolchain Integration

| Item | Priority | Complexity | Description |
|------|----------|------------|-------------|
| Round-Trip Validation | High | Medium | Assemble source → compare to ROM → highlight differences → navigate to source |
| Build Error Navigation | Medium | Low | Click build error → jump to source file:line |
| Component Extraction | Medium | Medium | Extract ROM component to standalone binary for reassembly |
| Patch Workflow | Low | Medium | Full workflow: edit ROM → generate patch → apply to clean ROM → verify |

### Recommended Starting Order

1. ~~**LST File Parser** (8B)~~ ✓ **Complete** — `core/lst_parser.py` with 69 tests
2. **MD Parser + Annotation Overlay** (8A) — Leverages the 5/5 documentation investment
3. **Logging Infrastructure** (8D) — Foundation for debugging future features
4. **Cross-Reference Builder** (8B) — High-value analysis capability
5. **Round-Trip Validation** (8E) — Key Rosetta integration feature

## Contributing

To add documentation for a tool:

1. Create `docs/toolbox/TOOLNAME.md` following existing template
2. Include:
   - Overview table with addresses and source files
   - Complete function reference
   - Data structures
   - Error codes
   - Source correlation
   - Usage example
   - JSON annotation block

3. Update `docs/toolbox/INDEX.md` with new entry
4. Add tests for any new romiigs functionality

## References

- Apple IIGS Toolbox Reference (Apple Computer)
- Apple IIGS Hardware Reference
- Apple IIGS GSToolbox ROM source (Apple GS/OS 6.0.1)
- ROM 04 prototype binary

---
*Last Updated: 2026-02-01*
*Version: 2.1*
