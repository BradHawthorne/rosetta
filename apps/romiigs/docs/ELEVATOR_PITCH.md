# romiigs - Apple IIGS ROM Archaeology Tool

## What Is It?

romiigs is an analysis tool for Apple IIGS firmware ROMs. It transforms raw binary ROM images into structured, navigable, annotated workspaces -- bridging the gap between raw hex bytes and the engineering knowledge captured in 22 fully-documented toolbox tools plus a per-bank ROM reference corpus.

Where a generic hex editor sees 256KB of anonymous bytes, romiigs sees Serial firmware, QuickDraw graphics engine, Memory Manager, Applesoft BASIC interpreter, Monitor debugger, and dozens of other identified components -- each with known boundaries, entry points, color coding, and linked documentation.

## What Makes It Different?

### 1. Component-Aware Architecture

romiigs doesn't treat a ROM as a flat blob. It understands the four-bank structure of the Apple IIGS ($FC through $FF), knows where each component lives, and maintains color-coded boundaries throughout every view. Select an address and the status bar tells you which component owns it. Navigate the memory map and each region is labeled and clickable. Compare two ROMs and the diff engine attributes each changed byte to its parent component.

The Bank $FF firmware components are pre-defined per ROM with verified addresses, sizes, signatures, and entry points (18 for ROM 01/03, 19 for ROM 04 -- Serial Driver, SmartPort, Diagnostics, Monitor, the slot ROMs, 80-column video firmware, Applesoft BASIC, and the CPU vectors). Twenty-two toolbox tools across three banks ($FC-$FE) are fully cataloged with function-level documentation.

### 2. 65816-Aware Disassembly with Intelligent Auto-Comments

The built-in disassembler tracks processor state -- the M, X, and E flags that determine whether the 65816 operates in 8-bit or 16-bit mode. This matters because a generic disassembler will produce wrong output for half the instructions in a 65816 ROM. romiigs follows REP/SEP/XCE instructions and adjusts operand sizes accordingly, producing accurate disassembly throughout.

Beyond basic disassembly, romiigs automatically generates contextual comments using six specialized detectors:

- **I/O Register Detection**: Identifies Apple IIGS hardware registers ($C000-$C0FF) with authoritative names from `hw_registers.py`. `LDA $C036` becomes `LDA $C036 ; CYAREG - Speed and motor detect register` rather than the common AI error of "speaker toggle".

- **Toolbox Call Detection**: Recognizes the `LDX #$xxxx / JSL $E10000` pattern and decodes tool/function numbers. `JSL $E10000` after `LDX #$0902` shows `Toolbox: Memory Manager NewHandle`.

- **GS/OS Call Detection**: Identifies system calls to `$E100B0` (GS/OS inline), `$E100A8` (ProDOS 16), and `$E100A0` (GS/OS stack).

- **Processor Mode Comments**: `REP #$30` shows `16-bit mode (A, X/Y)` instead of just the hex value.

- **Idiom Detection**: Common patterns like `PHB/PHK/PLB` are annotated as "Bank switch: save DBR, load PBR as DBR".

- **Branch Context**: Backward branches are labeled as loops (`Loop while not equal`), forward branches as skips (`Skip if zero`).

Symbol resolution connects the disassembly back to source code. The listing file parser reads two `.lst` formats -- modern AsmIIgs v2.0.0 output (the Rosetta toolchain) and the older MPW IIGS Assembler v1.2 listing layout -- extracting labels, comments, equate definitions, and procedure boundaries. A disassembly of the Serial driver doesn't show `JSR $FF008B` -- it shows `JSR SERIN ; Serial input handler`.

**Optional AI-assisted annotation.** Beyond the deterministic auto-comments, romiigs ships an *opt-in* LLM annotator that drives a **local Ollama** model over function-aware chunks (split at RTS/RTL/RTI boundaries) to draft prose descriptions, with an accept/edit/reject review workflow and per-checksum persistence. It is off by default and requires the `romiigs[ai]` extra plus a running Ollama host; the deterministic detectors never depend on it. AI-sourced regions sit at their own authority level (below listing files and user overrides), so a model guess can never overwrite a verified fact.

### 3. Documentation Integration

Twenty-two toolbox tools are documented to full reference quality, covering the toolbox resident in the ROM 04 prototype firmware. Each reference provides:

- Historical context explaining *why* each tool exists and what problem it solved
- ASCII architecture diagrams showing internal data flow
- Complete function references with 65816 stack frame layouts
- Data structure documentation with memory layouts
- Source-file correlation mapping ROM addresses to their originating source modules
- Error codes, usage examples, and cross-references

These aren't afterthought README files. They are structured Markdown references designed to be loaded as annotation overlays on the disassembly and hex views, turning ROM exploration into a guided experience rather than a guessing game.

The reference corpus lives at the Rosetta **repo root** (`docs/api/toolbox`, `docs/api/gsos`, `docs/rom`, `docs/hardware`), not inside the package. romiigs resolves it through a **marker-based, CWD-independent repo-root resolver** (`core/paths.py`: `find_repo_root` / `find_docs_base` / `find_toolbox_docs`) that walks *up* from the module until it finds the `docs/api/toolbox` marker. This replaced an earlier fixed parent-counting scheme that was off-by-one for some callers and silently loaded an empty corpus; the walk is now depth- and launch-directory-independent. romiigs consumes **only `*.md`** from this tree at runtime.

| Bank | Tools Documented | Examples |
|------|-----------------|----------|
| $FC | 10 tools | Memory Manager, Sound Manager, SANE (IEEE 754), Font Manager, Dialog Manager |
| $FD | 5 tools | Window Manager, Menu Manager, Control Manager, Note Synthesizer, Note Sequencer |
| $FE | 7 tools | Tool Locator, QuickDraw, Event Manager, Misc Tools, Desk Manager, Text Tools, Integer Math |

### 4. Content-Aware Region Classification

romiigs automatically classifies every byte in a ROM as code, data, strings, tables, pointers, fill, or structures through six heuristic detectors running in priority order: Vector Detector, Fill Detector, String Detector, Code Detector, Table Detector, and Pointer Detector. The detection engine respects a seven-level priority system (USER_OVERRIDE > LISTING_FILE > AI_ANNOTATION > JSON_DEFINITION > ANNOTATION > PLUGIN > AUTO_DETECTED) so authoritative sources always win over heuristics and machine guesses.

The region map drives the entire UI: the disassembler emits proper data directives (`DC.B`/`DC.W`/`DC.L`/`DS.B`) instead of producing wrong instruction disassembly for non-code regions. Navigating to an address automatically switches to the most appropriate view — Disassembly for code, Hex for data, Structure Inspector for known data structures. The memory map overlays semi-transparent region colors (CODE=blue, DATA=green, STRING=yellow, TABLE=orange, FILL=gray), and a region legend shows per-type byte counts with classification coverage percentage.

Users can manually classify regions via right-click context menus in both Hex and Disassembly views, and USER_OVERRIDE regions are never overwritten by auto-detection. Region maps persist per ROM checksum and reload automatically between sessions.

### 5. ROM Comparison and Patching

The diff engine performs byte-level comparison with intelligent gap merging -- consecutive differences within a configurable threshold are grouped into regions rather than reported as thousands of individual byte changes. Each diff region is attributed to the ROM component it falls within, so a comparison report reads as "Serial driver: 47 bytes changed in 3 regions" rather than a wall of hex addresses.

Patch export supports both IPS (International Patching System) and BPS (Beat Patching System) formats, with CRC32 verification and metadata embedding. The comparison dialog provides a visual side-by-side view with statistics, match percentages, and one-click export.

### 6. Rosetta Toolchain Integration

romiigs connects to the Rosetta build system -- a modern, owned reimplementation of the Apple IIGS development toolchain. It loads `rosetta.toml` project configurations, invokes the `asmiigs` assembler and `linkiigs` linker, captures build output, and enables error navigation (click a build error to jump to the source file and line).

The listing file parser closes the loop: assemble source code, generate a listing, load it into romiigs, and see every label and comment from the source overlaid on the ROM disassembly. This enables round-trip validation -- assemble reconstructed 65816 source, compare the output to the actual ROM binary, and identify every difference.

### 7. Analysis & Export Capabilities (in-core today; plugin framework planned)

romiigs ships its analysis and export capabilities **directly in the core** -- there is no `romiigs.plugins` package in the tree yet. A general plugin framework (loader, registry, base classes) is *designed but not yet implemented*; `RegionSource.PLUGIN` already reserves an authority level for it. What ships and works today:

- **Analysis** -- signature scanning (identifies ROM version and known Bank $FF patterns), string finding (ASCII and high-ASCII with Apple II awareness), checksum validation (simple sum, CRC-16, CRC-32, Apple IIGS native), and content-based region detection. Region detection runs through `core/detection_engine.py` + `core/detectors/`; signature scanning is exposed on the CLI (`romiigs-signatures`).

- **Export** -- IPS and BPS patch generation with CRC32 verification, via `core/patch_engine.py` / `core/patch_formats.py`.

The "plugin" phrasing from earlier drafts referred to these same capabilities; they are now described honestly as in-core features until the framework lands.

### 8. Command-Line Interface

`romiigs` (no suffix) launches the PySide6 GUI. For scripting and headless workflows, a unified `romiigs-cli` exposes six subcommands, backed by standalone helper entrypoints:

```
romiigs-cli info ROM03.bin --bank-order-report   # metadata, bank order, vectors, components
romiigs-cli peek ROM03.bin 00:FAE0 --cpu-mirror  # hexdump; resolves 00/01 firmware mirrors to FF/FE
romiigs-cli slice ROM4.bin --all --output-dir out # split into banks/components (romiigs-slice)
romiigs-cli compare a.bin b.bin --base-addr 0xFF0000  # hex diff        (romiigs-compare)
romiigs-cli signatures bank_FF.bin               # Bank $FF signature check (romiigs-signatures)
romiigs-cli deploy ROM5.bin ...                  # split into per-chip flash binaries (romiigs-deploy)
```

This keeps ROM inspection, slicing, comparison, signature validation, and flash-image deployment usable from CI and shell pipelines without opening the GUI.

## Feature Summary

| Category | Capabilities |
|----------|-------------|
| **ROM Support** | ROM 01 (128KB), ROM 03 (256KB), ROM 04 prototype (256KB), ROM 05 packer-generated custom ROMs (Lite/Extended/Max), plus Alpha/BT/PVT92/Tenspeed prototype variants; auto-detection via signature + MD5 checksum + size, most-specific match wins |
| **Region Classification** | 6 heuristic detectors, 19 region types, 7 priority levels, persistence per ROM checksum, user overrides |
| **Navigation** | Interactive memory map, component tree, function browser, entry point navigator, dependency graph, source correlation, address bar |
| **Hex Editor** | Hex/ASCII display, region-aware background coloring, inline disassembly, search (hex/ASCII), undo/redo, byte editing, right-click region classification |
| **Disassembly** | Full 65816 instruction set (256 opcodes, 25 addressing modes), M/X/E flag tracking, symbol resolution, region-aware data directives, export to .asm, 6 auto-comment types (I/O, toolbox, mode, idiom, pattern, OS calls) |
| **Structure Inspector** | 7 built-in Apple IIGS data structures, auto-trigger on STRUCTURE regions, field validation, bit-field decoding, pointer navigation |
| **Listing Parser** | AsmIIgs v2.0.0 and MPW v1.2 formats; extracts labels, comments, equates, PROCs, ENTRYs |
| **Comparison** | Byte-level diff, component-aware region merging, match statistics, markdown reporting |
| **Patching** | IPS export (with RLE), BPS export (with CRC32), diff-based patch generation |
| **Validation** | ROM checksum verification, signature scanning, CPU vector validation, anomaly detection |
| **Documentation** | 22 toolbox tools documented with function references, stack frames, architecture diagrams |
| **Build Integration** | Rosetta toolchain (`asmiigs`/`linkiigs`), project configuration, build output, error navigation |
| **AI Annotation** | Opt-in, local Ollama backend; function-aware chunking; accept/edit/reject review; off by default (`romiigs[ai]` extra) |
| **Analysis & Export** | In-core: signature scanner, string finder, checksum validator, region detector, IPS/BPS exporters; general plugin framework planned, not yet built |
| **CLI** | `romiigs-cli` (info / peek / slice / compare / signatures / deploy) plus standalone helpers; `romiigs` is the GUI entrypoint |
| **UI** | PySide6/Qt, light/dark themes, keyboard shortcuts, tabbed views, region overlay, status bar, tooltips |

## By the Numbers

| Metric | Value |
|--------|-------|
| Python source | ~54,000 lines across 108 modules (`src/romiigs/`) |
| Test suite | 1,270 test functions across 42 test modules (~16,600 lines) |
| Total codebase | ~74,900 lines across 167 Python files |
| Toolbox documentation | 22 tools documented (repo-root `docs/api/toolbox`) |
| ROM components defined | 18-19 Bank $FF firmware (per ROM) + 22 toolbox |
| Bank definitions | 24 JSON files (7 ROM variants + per-bank + bank catalog) |
| Analysis/export capabilities | 6 in-core (signature, string, checksum, region detect + IPS/BPS export); plugin framework planned |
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

*romiigs is part of the Rosetta project -- a modern reimplementation of the Apple IIGS development toolchain for preservation, research, and continued development.*
