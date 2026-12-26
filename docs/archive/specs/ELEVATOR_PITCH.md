# romiigs - Apple IIGS ROM Archaeology Tool

## What Is It?

romiigs is a specialized analysis tool for Apple IIGS firmware ROMs. It transforms raw binary ROM images into structured, navigable, annotated workspaces -- bridging the gap between raw hex bytes and the engineering knowledge captured in 21 comprehensive toolbox documentation files.

Where a generic hex editor sees 256KB of anonymous bytes, romiigs sees Serial firmware, QuickDraw graphics engine, Memory Manager, Applesoft BASIC interpreter, Monitor debugger, and 16 other identified components -- each with known boundaries, entry points, color coding, and linked documentation.

## What Makes It Different?

### 1. Component-Aware Architecture

romiigs doesn't treat a ROM as a flat blob. It understands the four-bank structure of the Apple IIGS ($FC through $FF), knows where each component lives, and maintains color-coded boundaries throughout every view. Select an address and the status bar tells you which component owns it. Navigate the memory map and each region is labeled and clickable. Compare two ROMs and the diff engine attributes each changed byte to its parent component.

Sixteen firmware components are pre-defined with verified addresses, sizes, signatures, and entry points. Twenty-one toolbox tools across three banks are fully cataloged with function-level documentation.

### 2. 65816-Aware Disassembly with Intelligent Auto-Comments

The built-in disassembler tracks processor state -- the M, X, and E flags that determine whether the 65816 operates in 8-bit or 16-bit mode. This matters because a generic disassembler will produce wrong output for half the instructions in a 65816 ROM. romiigs follows REP/SEP/XCE instructions and adjusts operand sizes accordingly, producing accurate disassembly throughout.

Beyond basic disassembly, romiigs automatically generates contextual comments using six specialized detectors:

- **I/O Register Detection**: Identifies Apple IIGS hardware registers ($C000-$C0FF) with authoritative names from `hw_registers.py`. `LDA $C036` becomes `LDA $C036 ; CYAREG - Config register` rather than the common AI error of "speaker toggle".

- **Toolbox Call Detection**: Recognizes the `LDX #$xxxx / JSL $E10000` pattern and decodes tool/function numbers. `JSL $E10000` after `LDX #$0901` shows `Toolbox: Memory Manager NewHandle`.

- **GS/OS Call Detection**: Identifies system calls to `$E100B0` (GS/OS inline), `$E100A8` (ProDOS 16), and `$E100A0` (GS/OS stack).

- **Processor Mode Comments**: `REP #$30` shows `16-bit mode (A, X/Y)` instead of just the hex value.

- **Idiom Detection**: Common patterns like `PHB/PHK/PLB` are annotated as "Bank switch: save DBR, load PBR as DBR".

- **Branch Context**: Backward branches are labeled as loops (`Loop while not equal`), forward branches as skips (`Skip if zero`).

Symbol resolution connects the disassembly back to original source code. The listing file parser reads both modern AsmIIgs v2.0.0 output and original Apple MPW IIGS Assembler v1.2 listings, extracting labels, comments, equate definitions, and procedure boundaries. A disassembly of the Serial driver doesn't show `JSR $FF008B` -- it shows `JSR SERIN ; Serial input handler`.

### 3. Documentation Integration

Twenty-one toolbox documentation files cover every tool in the ROM 04 firmware, all fully documented:

- Historical context explaining *why* each tool exists and what problem it solved
- ASCII architecture diagrams showing internal data flow
- Complete function references with 65816 stack frame layouts
- Data structure documentation with memory layouts
- Source file correlation mapping ROM addresses to original Apple source
- Error codes, usage examples, and cross-references

These aren't afterthought README files. They are structured references designed to be loaded as annotation overlays on the disassembly and hex views, turning ROM exploration into a guided experience rather than a guessing game.

| Bank | Tools Documented | Examples |
|------|-----------------|----------|
| $FC | 10 tools | Memory Manager, Sound Manager, SANE (IEEE 754), Font Manager, Dialog Manager |
| $FD | 5 tools | Window Manager, Menu Manager, Control Manager, Note Synthesizer, Note Sequencer |
| $FE | 6 tools | Tool Locator, QuickDraw, Event Manager, Misc Tools, Desk Manager, Text Tools |

### 4. Content-Aware Region Classification

romiigs automatically classifies every byte in a ROM as code, data, strings, tables, pointers, fill, or structures through six heuristic detectors running in priority order: Vector Detector, Fill Detector, String Detector, Code Detector, Table Detector, and Pointer Detector. The detection engine respects a six-level priority system (USER_OVERRIDE > LISTING_FILE > JSON_DEFINITION > ANNOTATION > PLUGIN > AUTO_DETECTED) so authoritative sources always win over heuristics.

The region map drives the entire UI: the disassembler emits proper data directives (`DC.B`/`DC.W`/`DC.L`/`DS.B`) instead of producing wrong instruction disassembly for non-code regions. Navigating to an address automatically switches to the most appropriate view — Disassembly for code, Hex for data, Structure Inspector for known data structures. The memory map overlays semi-transparent region colors (CODE=blue, DATA=green, STRING=yellow, TABLE=orange, FILL=gray), and a region legend shows per-type byte counts with classification coverage percentage.

Users can manually classify regions via right-click context menus in both Hex and Disassembly views, and USER_OVERRIDE regions are never overwritten by auto-detection. Region maps persist per ROM checksum and reload automatically between sessions.

### 5. ROM Comparison and Patching

The diff engine performs byte-level comparison with intelligent gap merging -- consecutive differences within a configurable threshold are grouped into regions rather than reported as thousands of individual byte changes. Each diff region is attributed to the ROM component it falls within, so a comparison report reads as "Serial driver: 47 bytes changed in 3 regions" rather than a wall of hex addresses.

Patch export supports both IPS (International Patching System) and BPS (Beat Patching System) formats, with CRC32 verification and metadata embedding. The comparison dialog provides a visual side-by-side view with statistics, match percentages, and one-click export.

### 6. Rosetta Toolchain Integration

romiigs connects to the Rosetta v2.0.0 build system -- an independent, compatible reimplementation of the Apple IIGS development toolchain. It loads `rosetta.toml` project configurations, invokes the AsmIIgs assembler and LinkIIgs linker, captures build output, and enables error navigation (click a build error to jump to the source file and line).

The listing file parser closes the loop: assemble source code, generate a listing, load it into romiigs, and see every label and comment from the source overlaid on the ROM disassembly. This enables round-trip validation -- assemble the original Apple source, compare the output to the actual ROM binary, and identify every difference.

### 7. Extensible Plugin System

Six built-in plugins across three plugin types support analysis and export:

- **Analysis Plugins** scan the ROM and report findings with severity levels. Built-in: signature scanner (identifies ROM version, known patterns), string finder (ASCII and high-ASCII with Apple II awareness), checksum validator (simple sum, CRC-16, CRC-32, Apple IIGS native), and region detector (auto-classifies ROM regions by content type).

- **Export Plugins** generate output from ROM data. IPS and BPS patch exporters are built in.

- **View Plugins** add custom visualization panels to the UI.

## Feature Summary

| Category | Capabilities |
|----------|-------------|
| **ROM Support** | ROM 01 (128KB), ROM 03 (256KB), ROM 04 (256KB); auto-detection via MD5 + size |
| **Region Classification** | 6 heuristic detectors, 19 region types, 6 priority levels, persistence per ROM checksum, user overrides |
| **Navigation** | Interactive memory map, component tree, function browser, entry point navigator, dependency graph, source correlation, address bar |
| **Hex Editor** | Hex/ASCII display, region-aware background coloring, inline disassembly, search (hex/ASCII), undo/redo, byte editing, right-click region classification |
| **Disassembly** | Full 65816 instruction set (256 opcodes, 25 addressing modes), M/X/E flag tracking, symbol resolution, region-aware data directives, export to .asm, 6 auto-comment types (I/O, toolbox, mode, idiom, pattern, OS calls) |
| **Structure Inspector** | 7 built-in Apple IIGS data structures, auto-trigger on STRUCTURE regions, field validation, bit-field decoding, pointer navigation |
| **Listing Parser** | AsmIIgs v2.0.0 and MPW v1.2 formats; extracts labels, comments, equates, PROCs, ENTRYs |
| **Comparison** | Byte-level diff, component-aware region merging, match statistics, markdown reporting |
| **Patching** | IPS export (with RLE), BPS export (with CRC32), diff-based patch generation |
| **Validation** | ROM checksum verification, signature scanning, CPU vector validation, anomaly detection |
| **Documentation** | 21 toolbox tools documented with function references, stack frames, architecture diagrams |
| **Build Integration** | Rosetta toolchain (AsmIIgs/LinkIIgs), project configuration, build output, error navigation |
| **Plugins** | 6 built-in: signature scanner, string finder, checksum validator, IPS/BPS exporters, region detector; extensible base classes |
| **UI** | PySide6/Qt, light/dark themes, keyboard shortcuts, tabbed views, region overlay, status bar, tooltips |

## By the Numbers

| Metric | Value |
|--------|-------|
| Python source | ~53,300 lines across 119 modules |
| Test suite | 1,126 tests, all passing (33 test files, ~14,300 lines) |
| Total codebase | ~67,600 lines across 152 Python files |
| Toolbox documentation | 21 tools, comprehensive coverage |
| ROM components defined | 16 firmware + 21 toolbox |
| Bank definitions | 15+ JSON files (multiple ROM versions) |
| Built-in plugins | 6 (4 analysis, 2 export) |
| Region detectors | 6 heuristic detectors |
| Region types | 19 classification types |
| Known data structures | 7 built-in Apple IIGS structures |
| Auto-comment sources | 6 types (I/O, toolbox, mode, idiom, pattern, OS) |
| Listing formats supported | 2 (AsmIIgs v2.0.0, MPW v1.2) |
| Addressing modes | 25 (complete 65816 ISA) |

## Who Is It For?

- **Retrocomputing preservationists** documenting and archiving Apple IIGS firmware
- **ROM hackers** modifying firmware with proper tooling instead of blind hex editing
- **Emulator developers** needing accurate understanding of ROM structure and entry points
- **Computer historians** studying Apple's late-1980s system software engineering
- **Toolchain developers** building or validating 65816 assemblers and linkers against reference ROMs

## The Core Insight

A ROM is not just data -- it is an engineering artifact with structure, intent, and history. romiigs treats it that way. Every feature is designed around the idea that understanding a ROM means understanding its components, its source code, its documentation, and its place in the evolution of the Apple IIGS platform.

Generic hex editors show you bytes. romiigs shows you the machine.

---

*romiigs is part of the Rosetta v2.0.0 project -- an independent, compatible reimplementation of the Apple IIGS development toolchain for preservation, research, and continued development.*
