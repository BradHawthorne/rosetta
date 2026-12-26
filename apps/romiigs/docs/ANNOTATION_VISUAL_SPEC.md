# romiigs - Annotation Visual Representation Specification

## Overview

This document specifies how the annotated ROM reference corpus is rendered in the
romiigs GUI so the documentation "comes alive" as an interactive, navigable view of
the ROM. It is a **design / UX specification**: the corpus-loading pipeline and the
core viewer widgets it drives are implemented, while the richer inline overlays
sketched below are a mix of shipped and planned behavior. Each strategy section below
calls out its features as **Current** (shipped) vs **Enhanced** (planned); the
authoritative proven/planned split is recorded in the *Implementation Status* section.

romiigs is a PySide6 ROM explorer. It loads its reference corpus from the Rosetta
repo-root `docs/` tree via the marker-based resolver in `core/paths.py`
(`find_repo_root` / `find_docs_base` / `find_toolbox_docs`), which walks upward until
it finds the directory containing the `docs/api/toolbox` marker. Resolution is
therefore both current-working-directory-independent and package-depth-independent —
it replaces the earlier fragile `parents[N]` arithmetic that loaded an empty corpus
depending on launch directory. At runtime romiigs consumes only Markdown (`*.md`);
the loader is the `DocsLoader` class in `core/ai_docs_loader.py`.

## Current Architecture

Counts below were measured against the live tree at audit time; the corpus grows, so
treat them as order-of-magnitude, not contractual.

```
┌───────────────────────────────────────────────────────────────────────┐
│                       Reference Corpus Flow                             │
├───────────────────────────────────────────────────────────────────────┤
│                                                                         │
│  Rosetta repo root   (located via the docs/api/toolbox marker)          │
│  docs/                                                                  │
│  ├── api/toolbox/    (~37 toolbox component *.md)                       │
│  ├── api/gsos/       (~84 GS/OS component *.md)                         │
│  ├── rom/                                                               │
│  │   ├── bank_fc/  ┐                                                    │
│  │   ├── bank_fd/  ├─ ROM knowledge base, bank-organized (~237 *.md);   │
│  │   ├── bank_fe/  │  bank_ff also holds the Bank $FF firmware          │
│  │   └── bank_ff/  ┘  component docs (AD3.5Driver, ATALK, Applesoft, …) │
│  └── hardware/       (I/O registers + undocumented features, *.md)      │
│           │                                                             │
│           v                                                             │
│              ┌───────────────────────────┐                             │
│              │  DocsLoader               │                             │
│              │  core/ai_docs_loader.py   │                             │
│              │  (root via core/paths.py) │                             │
│              └─────────────┬─────────────┘                             │
│                            │                                           │
│           ┌────────────────┼────────────────┐                         │
│           v                v                v                          │
│   ┌───────────────┐ ┌───────────────┐ ┌───────────────┐               │
│   │ Hex View      │ │ Disasm View   │ │ Memory Map    │               │
│   │ ui/editor/    │ │ ui/editor/    │ │ ui/memory_map/│               │
│   │ hex_view.py   │ │ disasm_view.py│ │ map_widget.py │               │
│   └───────────────┘ └───────────────┘ └───────────────┘               │
│                                                                         │
└───────────────────────────────────────────────────────────────────────┘
```

## Documentation Paths

All paths are relative to the Rosetta repo root, which is resolved by the
`docs/api/toolbox` marker rather than by the current working directory (see *Overview*).

| Content | Location | Status |
|---------|----------|--------|
| Toolbox component docs | `docs/api/toolbox/` | present (~37 `*.md`) |
| GS/OS component docs | `docs/api/gsos/` | present (~84 `*.md`) |
| Bank $FF firmware docs | `docs/rom/bank_ff/` | present |
| ROM knowledge base (per bank) | `docs/rom/{bank_fc,bank_fd,bank_fe,bank_ff}/` | present (~237 `*.md`) |
| Hardware / I/O registers | `docs/hardware/` | present |
| Owned recovered source | `docs/annotated/` | planned (CIDAR source-recovery output; not yet generated) |

The loader also opportunistically appends a legacy `docs/reference/` tree when present.
The GS/OS arm prefers an annotated-source path if one exists and otherwise falls back
to the owned `docs/api/gsos/` corpus above, which is the tree shipped in the public
checkout.

## Visual Representation Strategies

### 1. Memory Map Widget

**Current**: Color-coded rectangles showing component boundaries.

**Enhanced**:
```
┌─────────────────────────────────────────────────────────────────────┐
│                         Bank $FF Memory Map                          │
├─────────────────────────────────────────────────────────────────────┤
│                                                                       │
│  $FF0000 ┌────────────────┐                                          │
│          │  Serial Driver │ ◀── 99.8% validated                      │
│          │  512 bytes     │     Click for documentation              │
│  $FF0200 ├────────────────┤                                          │
│          │  (reserved)    │                                          │
│  $FF1C06 ├────────────────┤                                          │
│          │  AppleTalk     │ ◀── Hover: "RAM-loaded driver stub"      │
│          │  Patch         │                                          │
│  $FF3400 ├────────────────┤                                          │
│          │  AD3.5 Driver  │ ◀── Major rewrite from ROM3              │
│          │  8.5KB         │     (92% code changed)                   │
│  $FF5600 ├────────────────┤                                          │
│          │  SmartPort     │ ◀── Entry points marked                  │
│          │  3.5KB         │                                          │
│                                                                       │
│  Legend: ████ Validated  ░░░░ Unverified  ▓▓▓▓ ROM3→ROM4 diff        │
└─────────────────────────────────────────────────────────────────────┘
```

**Data Source**: Component definitions from ROM definitions + quality ratings from documentation

### 2. Hex View with Annotation Overlays

**Current**: Hex bytes with optional disassembly in margin.

**Enhanced**:
```
┌─────────────────────────────────────────────────────────────────────┐
│  Address    00 01 02 03 04 05 06 07   ASCII     Annotation           │
├─────────────────────────────────────────────────────────────────────┤
│  FF0000    [4C 0C 00]4C 65 01 4C 52   L..Le.LR  ┌──────────────────┐│
│            ▲▲▲▲▲▲▲▲▲                            │ JMP BASIC_ENTRY  ││
│            Entry point: SERIAL_BASIC_ENTRY      │ Documentation: ↗ ││
│                                                  └──────────────────┘│
│  FF0003    [4C 65 01]4C 52 07 4C CA   Le.LR.L.  JMP PASCAL_ENTRY    │
│                                                                       │
│  FF0006    [4C 52 07]4C CA 0A 5A 48   LR.L..ZH  JMP EXTENDED_ENTRY  │
│            │                                                          │
│            └──▶ Click: Jump to target address $0752                  │
│                                                                       │
│  FF0009    [4C CA 0A]5A 48 8E F8 C0   L..ZH...  JMP ATALK_DEQUEUE   │
│            ══════════════════════════════════                        │
│            ▲ Entry point boundary (dispatch table ends)              │
│                                                                       │
│  FF000C     5A 48 8E F8 C0 DA 48 A9   ZH....H.  PHY; PHX; LDA #...  │
│             └─ BASIC_ENTRY label from annotations                    │
└─────────────────────────────────────────────────────────────────────┘

Overlay Modes:
  [x] Entry Points    [ ] Data Structures    [x] Symbol Labels
  [ ] ROM3 Diff       [x] Comments           [ ] Validation Status
```

**Data Source**: Entry points from documentation tables, inline annotations from parsed markdown

### 3. Disassembly View with Rich Annotations

**Current**: 65816 disassembly with basic symbol substitution.

**Enhanced**:
```
┌─────────────────────────────────────────────────────────────────────┐
│ ┌─ AD3.5Driver:REGS_SETUP ─────────────────────────────────────────┐│
│ │                                                                   ││
│ │  ; ═══════════════════════════════════════════════════════════   ││
│ │  ; REGS_SETUP - Hardware Register Initialization                 ││
│ │  ; Entry: X = unit number (0 or 1)                               ││
│ │  ; Exit:  DBR = $E1, CYA/DISKREG configured                      ││
│ │  ; ═══════════════════════════════════════════════════════════   ││
│ │                                                                   ││
│ │  $FF4051  PHB                ; Save data bank                    ││
│ │  $FF4052  LDA #$E1           ; Driver variables in bank $E1     ││
│ │  $FF4054  PHA                ;                                   ││
│ │  $FF4055  PLB                ; Set DBR = $E1                     ││
│ │           ◀─────────────────── Click: View bank $E1 variables    ││
│ │  $FF4056  LDA >CYAREG        ; ◀── $C036: Speed/Motor control   ││
│ │           │                                                       ││
│ │           └──▶ CYAREG Register Layout:                           ││
│ │               ┌───┬───┬───┬───┬───┬───┬───┬───┐                  ││
│ │               │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │                  ││
│ │               ├───┼───┼───┼───┼───┼───┼───┼───┤                  ││
│ │               │SPD│POC│   │   │   │   │MTR│SLT│                  ││
│ │               └───┴───┴───┴───┴───┴───┴───┴───┘                  ││
│ │               SPD=1: 2.8MHz fast mode                            ││
│ │                                                                   ││
│ │  $FF4059  ORA #$80           ; Set fast mode (bit 7)             ││
│ │  $FF405B  AND #$FB           ; Clear motor slowdown (bit 2)      ││
│ │  $FF405D  STA >CYAREG        ;                                   ││
│ │                                                                   ││
│ └───────────────────────────────────────────────────────────────────┘│
│                                                                       │
│  [◀ Back to caller] [▶ Step into subroutine] [📋 Copy to clipboard]  │
└─────────────────────────────────────────────────────────────────────┘
```

**Data Source**:
- Function boundaries from firmware documentation (`docs/rom/bank_ff/`)
- Register / soft-switch layouts from `docs/hardware/iigs/IO_REGISTER_REFERENCE.md`
- Inline comments from source annotations

### 4. Entry Point Navigator

**Current**: List of entry points with addresses.

**Enhanced**:
```
┌─────────────────────────────────────────────────────────────────────┐
│  Entry Points - Serial Driver                          [Search: ___]│
├─────────────────────────────────────────────────────────────────────┤
│                                                                       │
│  ┌─ Dispatch Table ──────────────────────────────────────────────┐  │
│  │ $FF0000  SERIAL_BASIC_ENTRY   JMP $000C   PR#1/PR#2 entry    │  │
│  │ $FF0003  SERIAL_PASCAL_ENTRY  JMP $0165   Pascal protocol    │  │
│  │ $FF0006  SERIAL_EXT_ENTRY     JMP $0752   Extended (deprecated)│ │
│  │ $FF0009  SERIAL_ATALK_ENTRY   JMP $0ACA   AppleTalk dequeue  │  │
│  └───────────────────────────────────────────────────────────────┘  │
│                                                                       │
│  ┌─ Internal Routines ───────────────────────────────────────────┐  │
│  │ $FF000C  init_serial          Initialize SCC registers        │  │
│  │ $FF0045  set_baud_rate        Configure baud rate generator   │  │
│  │ $FF0089  read_byte            Read byte with flow control     │  │
│  │ $FF00A2  write_byte           Write byte with flow control    │  │
│  │ $FF00C5  check_carrier        Check DCD status                │  │
│  └───────────────────────────────────────────────────────────────┘  │
│                                                                       │
│  ┌─ Slot ROM Entry Points ───────────────────────────────────────┐  │
│  │ $FFC100  C1XX_ENTRY           Slot 1 (Modem port)             │  │
│  │ $FFC200  C2XX_ENTRY           Slot 2 (Printer port)           │  │
│  └───────────────────────────────────────────────────────────────┘  │
│                                                                       │
│  [📄 View Documentation] [🔍 Find References] [📊 Call Graph]        │
└─────────────────────────────────────────────────────────────────────┘
```

**Data Source**: Entry point tables parsed from component documentation

### 5. Call Graph Visualization

**Feature**: Interactive call graph from documentation.

```
┌─────────────────────────────────────────────────────────────────────┐
│  Call Graph: REGS_SETUP                                              │
├─────────────────────────────────────────────────────────────────────┤
│                                                                       │
│                    ┌─────────────┐                                   │
│                    │ SmartPort   │                                   │
│                    │ Dispatcher  │                                   │
│                    └──────┬──────┘                                   │
│                           │                                          │
│                           ▼                                          │
│              ┌────────────────────────┐                              │
│              │     REGS_SETUP         │ ◀── Current function        │
│              │  $FF4051 (142 bytes)   │                              │
│              └───────────┬────────────┘                              │
│                          │                                           │
│         ┌────────────────┼────────────────┐                          │
│         ▼                ▼                ▼                          │
│  ┌────────────┐   ┌────────────┐   ┌────────────┐                   │
│  │SetIWMmode  │   │ClearDSW    │   │EnblUnitX   │                   │
│  │$FF40A3     │   │$FF4BC2     │   │$FF4D15     │                   │
│  └────────────┘   └────────────┘   └────────────┘                   │
│                                                                       │
│  Legend: [━━] Current  [──] Calls  [◀─] Called by                   │
│                                                                       │
│  [Expand All] [Collapse] [Export SVG] [Back to Code]                │
└─────────────────────────────────────────────────────────────────────┘
```

**Data Source**: Call graph sections from component documentation (parsed from Mermaid or ASCII)

### 6. Diff Visualization (ROM3 vs ROM4)

**Enhancement to Compare View.** romiigs detects ROM versions 01 / 03 / 04, the
packer-generated ROM5, and prototype variants, so a version-to-version diff is a
first-class comparison target. The percentages and byte counts below are an
**illustrative mockup**, not measured output.

```
┌─────────────────────────────────────────────────────────────────────┐
│  ROM Comparison: ROM3 (Tenspeed) vs ROM4 (unreleased prototype)      │
├─────────────────────────────────────────────────────────────────────┤
│                                                                       │
│  Summary: 95.71% identical (11,236 bytes differ in 21 regions)      │
│                                                                       │
│  ┌─ Component Breakdown ────────────────────────────────────────┐   │
│  │                                                               │   │
│  │  Serial       ████████████████████████████████████  100%     │   │
│  │  ATalk        ████████████████████████████████████  100%     │   │
│  │  AD3.5 Driver ██░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░  7.5%     │   │
│  │  SmartPort    █████░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░  14.9%    │   │
│  │  Monitor      █████████████████████████████████████  98.3%    │   │
│  │  Applesoft    ████████████████████████████████████  100%     │   │
│  │                                                               │   │
│  └───────────────────────────────────────────────────────────────┘   │
│                                                                       │
│  ┌─ Region #3: AD3.5 Driver ($FF3400) - 8,054 bytes changed ────┐   │
│  │                                                               │   │
│  │  ROM3 (Tenspeed)          │  ROM4 (unreleased)              │   │
│  │  5A 48 8E F8 C0 DA 48...  │  A5 80 29 F0 48 68 09...        │   │
│  │  PHY; PHX; STX $C0F8...   │  LDA $80; AND #$F0...           │   │
│  │                            │                                  │   │
│  │  Semantic: IWM direct I/O  │  Semantic: SWIM ISM mode       │   │
│  │                                                               │   │
│  │  [View Side-by-Side] [Generate Patch] [View Documentation]   │   │
│  └───────────────────────────────────────────────────────────────┘   │
│                                                                       │
└─────────────────────────────────────────────────────────────────────┘
```

**Data Source**: Real-time binary comparison + documentation context

## Machine-Readable Annotation Format

To enable rich visualization, a documentation file may embed a machine-readable block.
This format is **implemented**: `core/annotations.py` parses the `ROMIIGS_ANNOTATIONS`
marker (the canonical marker name) out of the surrounding Markdown.

```markdown
<!-- ROMIIGS_ANNOTATIONS
{
  "component": "AD3.5Driver",
  "entry_points": [
    {
      "address": "0xFF3400",
      "name": "AD35_DISPATCH",
      "convention": "smartport_inline",
      "inputs": {"X": "unit", "cmdtab": "command_block"},
      "outputs": {"C": "error", "A": "error_code"}
    }
  ],
  "data_structures": [
    {
      "address": "0xE10400",
      "name": "UnitFlags",
      "size": 4,
      "layout": {
        "0": {"name": "UFstat", "bits": "7=mounted,6=MFM,5=FDHD,4=chukwait"},
        "1": {"name": "UnitID", "description": "SmartPort unit number"}
      }
    }
  ],
  "call_graph": "mermaid:call_graph_section",
  "validation_signature": "4C 0C 00 4C 65 01"
}
-->
```

This format:
- Embeds inside existing markdown (invisible in rendered docs)
- Provides structured data for programmatic access
- Links to Mermaid diagrams in the document
- Defines data structure layouts for popup displays

## Implementation Status

### Implemented (proven in the live tree)
- [x] Memory map with component highlighting (`ui/memory_map/map_widget.py`)
- [x] Hex view with region coloring (`ui/editor/hex_view.py`)
- [x] Disassembly view with annotations (`ui/editor/disasm_view.py`)
- [x] Entry point navigator (`ui/widgets/entry_navigator.py`)
- [x] Call graph widget (`ui/widgets/call_graph.py`)
- [x] ROM comparison / diff view (`romiigs-cli compare`, plus the GUI compare view)
- [x] Machine-readable annotation parsing — the `ROMIIGS_ANNOTATIONS` JSON block is
      parsed by `core/annotations.py`
- [x] Region detection engine — 6 `BaseDetector` subclasses (code, fill, pointer,
      string, table, vector) classifying bytes into 19 `RegionType` categories
      (`core/detection_engine.py`, `core/region_map.py`)
- [x] Opt-in AI annotation assist against a local Ollama server (`core/ai_annotation.py`;
      requires the optional `ai` extra and a running Ollama instance — never a hard
      dependency)

### Planned / Aspirational
- [ ] Rich hover popups for registers
- [ ] Inline ROM3/ROM4 diff **overlay** mode (side-by-side compare exists; an in-place
      overlay does not)
- [ ] Export to SVG / PNG

## Related Interfaces

- **GUI entry point:** `romiigs` (`romiigs.app:main`).
- **CLI entry point:** `romiigs-cli` (`romiigs.cli.main:main`) with subcommands
  `info`, `peek`, `slice`, `compare`, `signatures`, and `deploy`.
- **Region detection** is documented in
  [`REGION_DETECTION.md`](REGION_DETECTION.md); the reference-corpus quality bar
  in [`REFERENCE_QUALITY_SPEC.md`](REFERENCE_QUALITY_SPEC.md).

---
*Design spec aligned to the Rosetta v3.0.0 tree.*
*Last verified against the live `apps/romiigs` source: 2026-07-14.*
