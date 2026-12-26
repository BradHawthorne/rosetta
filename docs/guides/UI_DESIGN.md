# romiigs UI Design

`romiigs` is the Apple IIGS ROM explorer, editor, and validator shipped with the
Rosetta toolchain (canonical toolchain version **3.0.0**). It is a PySide6 desktop
application: ~74.5k Python lines across `apps/romiigs/`, gated in CI by the
`romiigs_core` + `romiigs_gui` ctest targets (part of the toolchain's 201/201
suite). This document describes the interface design and how each surface maps to
real code.

> Scope note: romiigs analyzes ROM **binaries** you supply (ROM 01 / 03 / 04, plus
> the ROM05 family). It renders meaning from Rosetta's own **owned knowledge bases**
> — not from any third-party annotated source. See "Design Philosophy" below.

## Design Philosophy

**Owned-knowledge-driven interface.** Every visualization and interaction in romiigs
is derived from facts romiigs itself carries, applied to the loaded ROM image and
layered with the user's own edits:

- **Structural facts about the ROM** produced by romiigs's own engines: the 65816
  disassembler (`core/disasm.py`), the region detection engine and its six heuristic
  detectors (`core/detection_engine.py`, `core/detectors/`), and cross-reference
  analysis (`core/xref.py`).
- **Owned reference databases** re-authored from public hardware/OS facts: the
  $C000–$C0FF I/O register database (`core/hw_registers.py`), the toolbox call
  decoder (`core/toolbox_reference.py`, `core/toolbox_numbers.py`), the built-in
  Apple IIGS data-structure definitions (`core/structure_defs.py`, 7 structures),
  soft-switch and vector tables (`core/soft_switch_reference.py`, `core/rom_vectors.py`,
  `core/e1_vectors.py`, `core/zeropage.py`, `core/bram_layout.py`).
- **User- and AI-supplied annotations** the analyst adds on top: manual comments,
  imported listing (`.lst`) symbols, and optional LLM-generated comments (Ollama, see
  [AI_SETUP_GUIDE.md](AI_SETUP_GUIDE.md)). Owned reference facts always win over
  auto-detection; user overrides always win over both.

The application never depends on verbatim vendor source. Meaning comes from romiigs's
owned databases plus whatever the analyst annotates — that is what makes the UI
explorable on any ROM the user legitimately provides.

## Information Architecture

### From Knowledge Base → To UI

| Knowledge source | UI component | Module | Interaction |
|------------------|--------------|--------|-------------|
| Region / memory map | Memory Map widget | `ui/memory_map/map_widget.py` | Click to navigate, hover for detail, region overlay |
| Entry points / vectors | Entry Point Navigator | `ui/widgets/entry_navigator.py` | Jump to address, show calling convention |
| Data structures | Structure Inspector | `ui/widgets/structure_inspector.py` | Overlay on hex view, field highlighting |
| Hardware registers | Register decode (auto-comments + tooltips) | `core/hw_registers.py` | Live decode, bit-field breakdown |
| Cross-references | Call / dependency graph | `ui/widgets/call_graph.py`, `dependency_graph.py`, `core/xref.py` | Who-calls / called-by, click to follow |
| Toolbox / GS-OS calls | Disasm auto-comments + Docs viewer | `core/toolbox_reference.py`, `ui/widgets/doc_viewer.py` | Inline decode, linked reference docs |
| User / AI annotations | Annotation panel + inline comments | `ui/widgets/annotation_panel.py`, `core/annotations.py` | Add / edit / accept / reject |
| Round-trip validation | Validation panel | `ui/widgets/validation_panel.py`, `core/roundtrip_validator.py` | Pass/fail checks, mismatch diff |

## Shipped Window Layout

romiigs is a **single three-pane tabbed window** — not a set of separate application
"modes." The window title is `Rosetta romiigs v2.0.0`, with ` - <file>` appended once a
ROM is loaded (`main_window.py`) — built from romiigs's **own** package version, which
tracks an independent release cycle from the toolchain's 3.0.0. Each pane is a
`QTabWidget`; the analyst arranges tabs to suit the task at hand. The task-focused
arrangements documented later ("Workflows") are just useful tab combinations within
this one window.

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ Rosetta romiigs v2.0.0 - ROM03.bin                              [─][□][×]      │
├────────────┬───────────────────────────────────┬─────────────────────────────┤
│ LEFT tabs  │ CENTER tabs                       │ RIGHT tabs                   │
│ (navigate) │ (edit / view bytes)               │ (analyze / build)            │
├────────────┼───────────────────────────────────┼─────────────────────────────┤
│ ROM        │ Hex        (editor/hex_view.py)    │ Progress  (pipeline_widget)  │
│ Entry      │ Disasm     (editor/disasm_view.py) │ Source    (source_correlation)│
│ Funcs      │ Source     (editor/source_editor)  │ Docs      (doc_viewer)       │
│ Deps       │                                   │ Structure (structure_inspector)│
│ Calls      │                                   │ AI        (annotation_panel)  │
│ Info       │                                   │ Validate  (validation_panel)  │
│            │                                   │ Patch     (patch_panel)       │
│ (rom_tree, │                                   │ Constraints / Variants        │
│  entry_nav,│                                   │ Build / Pack / Layout / Export │
│  function_ │                                   │                              │
│  browser,  │                                   │                              │
│  dependency│                                   │                              │
│  _graph,   │                                   │                              │
│  call_graph│                                   │                              │
│  dashboard)│                                   │                              │
└────────────┴───────────────────────────────────┴─────────────────────────────┘
                                    (main_window.py)
```

| Pane | Tabs (in order) | Backing widgets |
|------|-----------------|-----------------|
| Left | ROM · Entry · Funcs · Deps · Calls · Info | `rom_tree`, `entry_navigator`, `function_browser`, `dependency_graph`, `call_graph`, `dashboard` |
| Center | Hex · Disasm · Source | `editor/hex_view`, `editor/disasm_view`, `editor/source_editor` |
| Right | Progress · Source · Docs · Structure · AI · Validate · Patch · Constraints · Variants · Build · Pack · Layout · Export | `pipeline_widget`, `source_correlation`, `doc_viewer`, `structure_inspector`, `annotation_panel`, `validation_panel`, `patch_panel`, `constraints_panel`, `variant_panel`, `build_panel`, `packer_panel`, `bank_layout_editor`, `openrom_panel` |

## Workflows

The following illustrate task-focused arrangements of the panes above. They are
mockups of intent, not literal screenshots.

### 1. ROM Archaeology (default)

Understand ROM structure: ROM tree + memory map on the left/top, hex/disasm in the
center, info panel below.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Rosetta romiigs v2.0.0 - ROM03.bin                            [─][□][×]      │
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Component Tree ─┐ ┌─ Memory Map ────────────────────────────────────────┐│
│ │ ▼ Bank $FF       │ │ $FF0000 ████ Serial    ░░░░░ ATalk Patch           ││
│ │   ▼ Serial       │ │ $FF3400 ████████████ AD3.5 Driver                  ││
│ │     BASIC_ENTRY  │ │ $FF5600 ██████ SmartPort    ████ Diagnostics       ││
│ │     PASCAL_ENTRY │ │ $FF7600 ████████████████████████████ Monitor       ││
│ │     EXT_ENTRY    │ │ $FFC100 █ Slots ████████████████ Applesoft         ││
│ │     ATDEQ_ENTRY  │ └──────────────────────────────────────────────────────┘│
│ │   ▼ SmartPort    │                                                        │
│ │   ▼ Monitor      │ ┌─ Hex / Disasm ───────────────────────────────────────┐│
│ │   ...            │ │ [Hex] [Disasm] [Source]                              ││
│ └──────────────────┘ │                                                      ││
│                      │ BASIC_ENTRY:                    ; auto: entry vector ││
│ ┌─ Info Panel ─────┐ │ $FF0000  4C 0C 00  JMP  $000C   ; -> MAIN_DISPATCH  ││
│ │ Component: Serial│ │ PASCAL_ENTRY:                                        ││
│ │ Size: 4,096 bytes│ │ $FF0003  4C 65 01  JMP  $0165   ; Pascal protocol   ││
│ │ ROM3=ROM4: Yes   │ │ EXT_ENTRY:                                          ││
│ │                  │ │ $FF0006  4C 52 07  JMP  $0752   ; Extended calls    ││
│ │ Entry Points: 4  │ │ ATDEQ_ENTRY:                                        ││
│ │ Data Structs: 2  │ │ $FF0009  4C CA 0A  JMP  $0ACA   ; AppleTalk dequeue ││
│ │ Xrefs In: 12     │ │ MAIN_DISPATCH:                                       ││
│ │ Xrefs Out: 8     │ │ $FF000C  5A        PHY                               ││
│ │                  │ │ $FF000D  48        PHA                               ││
│ │ [View Docs]      │ │ $FF000E  8E F8 07  STX  $07F8                        ││
│ └──────────────────┘ └──────────────────────────────────────────────────────┘│
├─────────────────────────────────────────────────────────────────────────────┤
│ $FF0000 │ Serial Driver │ BASIC_ENTRY │ JMP $000C                           │
└─────────────────────────────────────────────────────────────────────────────┘
```

Inline comments (`; auto: …`) are generated by romiigs's own auto-comment pass in
`core/disasm.py` (I/O registers, toolbox calls, processor-mode changes, idioms), plus
any user/AI annotations — never lifted from third-party source.

### 2. Comparison

Analyze differences between ROM revisions (ROM 01 / 03 / 04 / ROM05 family) using the
`comparison/diff_view.py` widget over `core/diff_engine.py`.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs — Comparison: ROM03 vs ROM04                          [─][□][×]      │
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Diff Summary ───┐ ┌─ Side-by-Side ──────────────────────────────────────┐│
│ │                  │ │ ROM03                   │ ROM04                     ││
│ │ Total: 11,548 B  │ ├─────────────────────────┼───────────────────────────┤│
│ │ Regions: 15      │ │ $FF3400  4C 00 34       │ $FF3400  4C 12 34         ││
│ │                  │ │ $FF3403  20 45 36       │ $FF3403  20 57 36  ← DIFF ││
│ │ ▼ Changed        │ │ $FF3406  A9 00          │ $FF3406  A9 00            ││
│ │   AD3.5: 8,054 B │ │ $FF3408  85 42          │ $FF3408  85 42            ││
│ │   SmartPort: 3K  │ │ ...                     │ ...                       ││
│ │   Monitor: 434 B │ │                         │                           ││
│ │                  │ └─────────────────────────┴───────────────────────────┘│
│ │ ▼ Identical      │                                                        │
│ │   Serial         │ ┌─ Diff Detail ───────────────────────────────────────┐│
│ │   Applesoft      │ │ Region: AD3.5 Driver ($FF3400-$FF55FF)              ││
│ │   Slot ROMs      │ │ ROM03: 8,704 bytes │ ROM04: 8,704 bytes            ││
│ │   Autostart      │ │ Differences: 8,054 bytes (92.5% changed)            ││
│ │                  │ │                                                      ││
│ └──────────────────┘ │ Component-aware diff aligns regions before          ││
│                      │ comparing, so shifted code is matched by component.  ││
│ ┌─ Patch Gen ──────┐ │                                                      ││
│ │ Format: [IPS ▼]  │ │ Key changes (by region):                            ││
│ │ Direction:       │ │ - AD3.5 driver rewrite                              ││
│ │ [ROM03→ROM04]    │ │ - SmartPort revisions                               ││
│ │                  │ │ - Monitor tweaks                                    ││
│ │ [Generate Patch] │ └──────────────────────────────────────────────────────┘│
│ └──────────────────┘   Patch export: IPS + BPS (core/patch_engine.py,       │
│                        core/patch_formats.py)                                │
└─────────────────────────────────────────────────────────────────────────────┘
```

### 3. Round-Trip Validation

Cross-check **disassembly accuracy** by re-walking romiigs's own disassembly against the
loaded ROM's bytes (`core/roundtrip_validator.py`, surfaced by
`ui/widgets/validation_panel.py`). This is a self-consistency check on the ROM that is
loaded — not a comparison against any external "reference" image.

**What the panel proves today (size/opcode-consistency).** `RoundTripValidator` walks the
ROM, confirms every byte decodes to a known 65816 opcode at the correct M/X-aware length
(keeping the instruction stream in phase), and re-derives each opcode from its
disassembled mnemonic + addressing mode. It does **not** yet re-encode operand *values*
through the assembler: the class attribute `RoundTripValidator.ENCODES_OPERANDS` is
`False`, so a PASS means "size/opcode-consistent" — **not** "reassembles to identical
operand bytes." Full operand-level, `asmiigs`-backed re-encoding is planned (wiring
`_encode_instruction` to `asmiigs`).

Separately — at the toolchain level, not through this panel — the Rosetta `asmiigs` +
`linkiigs` tools already reassemble the owned GS/OS kernel **byte-identically** to its
recorded golden (north-star acceptance #76, verified 2026-07-13). Wiring the round-trip
panel to that same assembler is exactly what would upgrade this ROM-side check from
size/opcode-consistency to a true byte-identical round-trip.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs — Round-Trip Validation                               [─][□][×]      │
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Validation Status ──────────────────────────────────────────────────────┐│
│ │ Loaded ROM: ROM03 (256KB)          │  Checksum: ✓ c75b0c6934d7           ││
│ │ Round-trip: 3 banks OK, 1 pending  │  Match: 99.8% (regions in progress) ││
│ └──────────────────────────────────────────────────────────────────────────┘│
│                                                                             │
│ ┌─ Region Checks ──────┐ ┌─ Mismatch Detail ───────────────────────────────┐│
│ │ ✓ Entry vectors      │ │ Address   ROM byte  Reassembled  Cause          ││
│ │ ✓ Bank checksums     │ ├───────────────────────────────────────────────────┤│
│ │ ✓ Vector table       │ │ $FF0ED5   D5 0E     D0 0E    operand size (M/X) ││
│ │ ⚠ Serial (99.8%)     │ │ $FF0EE5   E5 0E     E0 0E    operand size (M/X) ││
│ │ ? AD3.5 (pending)    │ │ $FF0EF5   F5 0E     F0 0E    region misclassed  ││
│ │ ? SmartPort          │ │ ...                                              ││
│ │ ? Monitor            │ │                                                  ││
│ │ ? Applesoft          │ │ Analysis: mismatches trace to region typing /   ││
│ │                      │ │ M/X flag state, not the assembler. Reclassify   ││
│ │                      │ │ the region (or fix flags) and re-run.           ││
│ └──────────────────────┘ └──────────────────────────────────────────────────┘│
│ ┌─ Fix Loop ───────────────────────────────────────────────────────────────┐│
│ │ Round-trip surfaces a byte that did not reproduce → jump to it in the     ││
│ │ hex/disasm view → adjust region type or M/X state → re-validate. A clean  ││
│ │ pass means every opcode decoded at the correct size, staying in phase.    ││
│ │ [Go to Mismatch] [Reclassify Region] [Re-validate]                        ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 4. Structure Overlay

Explore built-in Apple IIGS data structures at the cursor using
`ui/widgets/structure_inspector.py` over `core/structure_defs.py`. The seven built-in
definitions are: **ToolDispatchEntry, InterruptVectorEntry, EventRecord, WindowRecord,
ControlRecord, SmartPortDIB, MemoryBlock**. Additional structures can be described in
user JSON definitions.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs — Structure Overlay                                   [─][□][×]      │
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Structure Selector ─┐ ┌─ Hex with Structure Overlay ────────────────────┐│
│ │ ▼ Built-in           │ │                                                  ││
│ │   ToolDispatchEntry  │ │ $E11DD8  ┌─ EventRecord ──────────────────────┐ ││
│ │   InterruptVector... │ │          │ what:    01 00        → mouseDown  │ ││
│ │   EventRecord ←      │ │          │ message: 00 00 00 00              │ ││
│ │   WindowRecord       │ │          │ when:    12 34 56 78  → ticks     │ ││
│ │   ControlRecord      │ │          │ where:   40 00 80 00  → (128,64)  │ ││
│ │   SmartPortDIB       │ │          │ modifiers:00 01                   │ ││
│ │   MemoryBlock        │ │          └────────────────────────────────────┘ ││
│ │ ▼ User (JSON)        │ │                                                  ││
│ │   (add definitions)  │ │ Auto-triggered when the cursor enters a         ││
│ │                      │ │ STRUCTURE region.                               ││
│ └──────────────────────┘ └──────────────────────────────────────────────────┘│
│                                                                             │
│ ┌─ Structure Definition ───────────────────────────────────────────────────┐│
│ │ EventRecord (16 bytes)                     From: core/structure_defs.py   ││
│ │ ┌────────────────────────────────────────────────────────────────────┐   ││
│ │ │ Offset │ Size │ Name      │ Type  │ Description                    │   ││
│ │ ├────────┼──────┼───────────┼───────┼────────────────────────────────┤   ││
│ │ │ $00    │ 2    │ what      │ Word  │ Event type code                │   ││
│ │ │ $02    │ 4    │ message   │ Long  │ Event-specific message         │   ││
│ │ │ $06    │ 4    │ when      │ Long  │ Tick count                     │   ││
│ │ │ $0A    │ 2    │ where_v   │ Word  │ Mouse vertical position        │   ││
│ │ │ $0C    │ 2    │ where_h   │ Word  │ Mouse horizontal position      │   ││
│ │ │ $0E    │ 2    │ modifiers │ Word  │ Modifier / button flags        │   ││
│ │ └────────────────────────────────────────────────────────────────────┘   ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 5. Hardware Register Decode

Explore hardware-register access. Register meaning comes from the owned I/O register
database `core/hw_registers.py` (the $C000–$C0FF space); the disassembler auto-comments
loads/stores against these addresses.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs — Hardware Register Decode                            [─][□][×]      │
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Hardware Blocks ────┐ ┌─ Register Map ──────────────────────────────────┐│
│ │ ▼ SCC (Z8530)        │ │ Z8530 SCC - Serial Communications Controller    ││
│ │   Channel A (Port 2) │ │                                                  ││
│ │   Channel B (Port 1) │ │ Port 1 (Modem) - Channel B                       ││
│ │ ▼ IWM/SWIM           │ │ ┌────────┬──────────┬─────────────────────────┐  ││
│ │   Phase Lines        │ │ │ Addr   │ Register │ Referenced by code at   │  ││
│ │   Mode Register      │ │ ├────────┼──────────┼─────────────────────────┤  ││
│ │ ▼ VGC                │ │ │ $C039  │ Command  │ $FF0045: STA $C039      │  ││
│ │   Border Color       │ │ │ $C03B  │ Data     │ $FF0089: LDA $C03B      │  ││
│ │   Scanline IRQ       │ │ └────────┴──────────┴─────────────────────────┘  ││
│ │ ▼ DOC (Ensoniq)      │ │                                                  ││
│ │   Oscillators        │ │ Port 2 (Printer) - Channel A                     ││
│ │   Wavetables         │ │ ┌────────┬──────────┬─────────────────────────┐  ││
│ │ ▼ ADB                │ │ │ $C038  │ Command  │ $FF0052: STA $C038      │  ││
│ │   Keyboard           │ │ │ $C03A  │ Data     │ $FF0096: LDA $C03A      │  ││
│ │   Mouse              │ │ └────────┴──────────┴─────────────────────────┘  ││
│ └──────────────────────┘ └──────────────────────────────────────────────────┘│
│                                                                             │
│ ┌─ Register Detail: SCC Write Register 5 ──────────────────────────────────┐│
│ │ Address: $C039 (after selecting WR5)     From: core/hw_registers.py       ││
│ │                                                                          ││
│ │ Bit Layout:                                                              ││
│ │ ┌───┬───┬───┬───┬───┬───┬───┬───┐                                        ││
│ │ │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │                                        ││
│ │ └─┬─┴─┬─┴───┴─┬─┴─┬─┴───┴─┬─┴─┬─┘                                        ││
│ │   │   │       │   │       │   └── Tx CRC enable                          ││
│ │   │   │       │   │       └────── RTS                                    ││
│ │   │   │       │   └────────────── SDLC/CRC-16                            ││
│ │   │   │       └────────────────── Tx Enable                              ││
│ │   │   └────────────────────────── Send Break                             ││
│ │   │   └────────────────────────── Tx bits: 00=5, 01=7, 10=6, 11=8        ││
│ │   └────────────────────────────── DTR                                    ││
│ │                                                                          ││
│ │ Code References (from xref):                                             ││
│ │   $FF0234: LDA #$68  ; Tx enable, 8 bits, DTR high                       ││
│ │   $FF0567: LDA #$60  ; Tx enable, 8 bits, DTR low                        ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 6. Cross-Reference

Explore call relationships via `ui/widgets/call_graph.py` and `dependency_graph.py`,
both driven by `core/xref.py` (JSR/JSL/JMP target tracking).

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs — Cross-Reference                                     [─][□][×]      │
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Call Graph ─────────────────────────────────────────────────────────────┐│
│ │                                                                          ││
│ │                    ┌──────────────┐                                      ││
│ │                    │ BASIC PR#1   │                                      ││
│ │                    └──────┬───────┘                                      ││
│ │                           │ JSL                                          ││
│ │                           ▼                                              ││
│ │    ┌──────────────────────────────────────┐                              ││
│ │    │         BASIC_ENTRY ($FF0000)         │                              ││
│ │    └──────────────────┬───────────────────┘                              ││
│ │                       │ JMP                                              ││
│ │                       ▼                                                  ││
│ │    ┌──────────────────────────────────────┐                              ││
│ │    │       MAIN_DISPATCH ($FF000C)         │                              ││
│ │    └───┬──────────────┬───────────────┬───┘                              ││
│ │        ▼              ▼               ▼                                  ││
│ │   ┌─────────┐   ┌───────────┐   ┌───────────┐                            ││
│ │   │GET_SLOT │   │INIT_SERIAL│   │WRITE_CHAR │                            ││
│ │   │$FF073C  │   │$FF0160    │   │$FF0280    │                            ││
│ │   └─────────┘   └─────┬─────┘   └─────┬─────┘                            ││
│ │                       ▼               ▼                                  ││
│ │                 ┌──────────┐   ┌───────────┐                             ││
│ │                 │SET_BAUD  │   │WAIT_TX    │                             ││
│ │                 │$FF0360   │   │$FF02B0    │                             ││
│ │                 └──────────┘   └───────────┘                             ││
│ └──────────────────────────────────────────────────────────────────────────┘│
│                                                                             │
│ ┌─ Xref Table: MAIN_DISPATCH ($FF000C) ────────────────────────────────────┐│
│ │ Called By (3):                    │ Calls (8):                           ││
│ │ ├─ $FF0000 BASIC_ENTRY  (JMP)     │ ├─ $FF073C GET_SLOT_BASE (JSR)       ││
│ │ ├─ $FFC100 C1XX_ENTRY   (JSL)     │ ├─ $FF0C2A SETUP_CHANNEL (JSR)       ││
│ │ └─ $FFC200 C2XX_ENTRY   (JSL)     │ ├─ $FF0160 INIT_SERIAL   (JSR)       ││
│ │                                   │ ├─ $FF0280 WRITE_CHAR    (JSR)       ││
│ │                                   │ └─ ...                               ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 7. Documentation

View reference documentation and annotations alongside code via
`ui/widgets/doc_viewer.py`. The doc tree is romiigs's **own** owned material — the
toolbox reference set under `docs/api/toolbox/` and the user's/AI's annotations — not
any third-party source listing. Addresses inside a doc are clickable and navigate the
hex/disasm view.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs — Documentation                                       [─][□][×]      │
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Doc Tree ───────────┐ ┌─ Markdown Viewer ───────────────────────────────┐│
│ │ ▼ Toolbox Reference  │ │ # Event Manager                                  ││
│ │   EVENT_MANAGER.md ← │ │                                                  ││
│ │   CONTROL_MANAGER.md │ │ ## Purpose                                        ││
│ │   WINDOW_MANAGER.md  │ │                                                  ││
│ │   DIALOG_MANAGER.md  │ │ The Event Manager collects and dispatches user   ││
│ │   ...  (docs/api/    │ │ and system events to the running application...  ││
│ │        toolbox/)     │ │                                                  ││
│ │ ▼ Annotations        │ │ ## Key Calls                                      ││
│ │   (user + AI, per    │ │  - GetNextEvent   ($0A06)                         ││
│ │    ROM checksum)     │ │  - EventAvail     ($0B06)                         ││
│ └──────────────────────┘ │  - TaskMaster     ($1D06)                         ││
│                          │                                                  ││
│ ┌─ Linked Code ────────┐ │ [Click an address to jump to the hex/disasm view]││
│ │ Entry Points:        │ │                                                  ││
│ │ • BASIC_ENTRY  →     │ │                                                  ││
│ │ • PASCAL_ENTRY →     │ │                                                  ││
│ │ Data Structures:     │ │                                                  ││
│ │ • EventRecord    →   │ │                                                  ││
│ │ • WindowRecord   →   │ │                                                  ││
│ │ [Sync with Code]     │ │                                                  ││
│ └──────────────────────┘ └──────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

## Widget Specifications

### Memory Map Widget (`ui/memory_map/map_widget.py`)

Driven by the region map (`core/region_map.py`) and component definitions
(`core/component.py`):

```
Features:
- Component regions from detected + user-defined region maps
- Multi-bank, color-coded by region type; per-type byte counts in the legend
- Hover shows: name, size, description, region type
- Click navigates to address; right-click: View Docs / Disassemble / Compare
- Zoom to byte level or bank level
- Overlay mode: region-type coloring and validation status
```

### Entry Point Navigator (`ui/widgets/entry_navigator.py`)

From detected entry vectors and imported symbols:

```
┌─ Entry Points ────────────────────────────────────────────┐
│ Component: Serial                          [Filter: ___]  │
├───────────┬──────────┬────────────────────────────────────┤
│ Address   │ Name     │ Calling Convention                 │
├───────────┼──────────┼────────────────────────────────────┤
│ $FF0000   │ BASIC    │ A=char, X=slot                     │
│ $FF0003   │ PASCAL   │ A=cmd, X=slot                      │
│ $FF0006   │ EXT      │ A=func, XY=params                  │
│ $FF0009   │ ATDEQ    │ (internal)                         │
└───────────┴──────────┴────────────────────────────────────┘
│ [Jump] [View Docs] [Show Callers] [Show Callees]          │
└───────────────────────────────────────────────────────────┘
```

### Structure Inspector (`ui/widgets/structure_inspector.py`)

Overlays a `core/structure_defs.py` definition on the bytes at the cursor:

```
┌─ Structure: EventRecord @ $E11DD8 ────────────────────────┐
│                                                           │
│  ┌─────────┬─────────┬─────────┬─────────┐               │
│  │ what    │ message │ when    │ where   │               │
│  │ 00 06   │ 00000000│ 12345678│ 40008000│               │
│  └────┬────┴────┬────┴────┬────┴────┬────┘               │
│       ▼         ▼         ▼         ▼                     │
│   mouseDown   (none)    ticks     (128,64)               │
│                                                           │
│ [Jump to Field] [View Definition] [Watch]                │
└───────────────────────────────────────────────────────────┘
```

### Hardware Register Viewer (`core/hw_registers.py`)

Decodes a $C0xx register's bit fields with the current value:

```
┌─ SCC Write Register 5 ────────────────────────────────────┐
│ Address: $C039 (WR5 selected)                             │
│                                                           │
│ ┌─7─┬─6─┬─5─┬─4─┬─3─┬─2─┬─1─┬─0─┐                        │
│ │DTR│Tx │Brk│TxE│SD │   │RTS│CRC│  Current: $68          │
│ │ 0 │1 1│ 0 │ 1 │ 0 │ 0 │ 0 │ 0 │                        │
│ └───┴───┴───┴───┴───┴───┴───┴───┘                        │
│                                                           │
│ Decoded:                                                  │
│   DTR: Low (inactive)                                     │
│   Tx bits: 8 data bits                                    │
│   Send Break: No                                          │
│   Tx Enable: Yes                                          │
│   RTS: Low                                                │
│                                                           │
│ Code setting this value (via xref):                       │
│   $FF0234: LDA #$68                                       │
│   $FF0237: STA SCCCMD                                     │
└───────────────────────────────────────────────────────────┘
```

### Annotation Overlay (`ui/widgets/annotation_panel.py`, `core/annotations.py`)

Disassembly comments come from four owned sources, tagged by `comment_source`
in `core/disasm.py` (`user`, `listing`, `ai`, and the `auto_*` family) and merged
by priority (user comments > listing-file symbols > AI annotation > auto-detected):

```
$FF000C  5A         PHY                  ; auto: save Y (idiom)
$FF000D  48         PHA                  ; user: save char to output
$FF000E  8E F8 07   STX  $07F8           ; auto: store slot
$FF0011  20 3C 07   JSR  $073C           ; xref: GET_SLOT_BASE
$FF0014  BF 82 00   LDA  $E10082,X       ; auto: read SCC status (RR0)
         E1
```

## Data Flow

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                              romiigs Data Flow                              │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                             │
│  ┌──────────────┐   ┌──────────────────────┐   ┌──────────────────────┐    │
│  │ ROM Binary   │   │ Owned Knowledge Bases│   │ User + AI Annotations│    │
│  │ (.bin file)  │   │ hw_registers,        │   │ manual comments,     │    │
│  │ ROM01/03/04/ │   │ toolbox_reference,   │   │ .lst symbols, Ollama │    │
│  │ ROM05 family │   │ structure_defs,      │   │ (AI_SETUP_GUIDE.md)  │    │
│  │              │   │ vectors, soft switch │   │                      │    │
│  └──────┬───────┘   └──────────┬───────────┘   └──────────┬───────────┘    │
│         │                      │                          │                 │
│         ▼                      ▼                          ▼                 │
│  ┌─────────────────────────────────────────────────────────────────────┐   │
│  │                         romiigs Core                                │   │
│  │  ┌────────────┐ ┌───────────────┐ ┌──────────┐ ┌──────────────────┐ │   │
│  │  │Disassembler│ │Detection Eng. │ │ Xref     │ │ Round-Trip       │ │   │
│  │  │(65816,     │ │(+6 detectors) │ │ Analysis │ │ Validator        │ │   │
│  │  │ disasm.py) │ │detection_eng. │ │ xref.py  │ │ roundtrip_valid. │ │   │
│  │  └─────┬──────┘ └───────┬───────┘ └────┬─────┘ └────────┬─────────┘ │   │
│  │        └────────────────┴──────┬───────┴────────────────┘           │   │
│  │                                ▼                                     │   │
│  │                   ┌─────────────────────────┐                        │   │
│  │                   │    Unified Data Model   │                        │   │
│  │                   │  - Addresses / regions  │                        │   │
│  │                   │  - Instructions         │                        │   │
│  │                   │  - Annotations          │                        │   │
│  │                   │  - Structures           │                        │   │
│  │                   │  - Xrefs                │                        │   │
│  │                   │  - Validation status    │                        │   │
│  │                   └───────────┬─────────────┘                        │   │
│  └───────────────────────────────┼──────────────────────────────────────┘   │
│         ┌───────────────┬─────────┼─────────┬───────────────┐               │
│         ▼               ▼         ▼         ▼               ▼               │
│  ┌────────────┐ ┌────────────┐ ┌──────────┐ ┌───────────┐ ┌────────────┐   │
│  │ Hex View   │ │ Disasm     │ │ Memory   │ │ Validate  │ │ Compare /  │   │
│  │ + overlay  │ │ + comments │ │ Map      │ │ panel     │ │ Patch      │   │
│  └────────────┘ └────────────┘ └──────────┘ └───────────┘ └────────────┘   │
│         └───────────────┴─────────┬─────────┴───────────────┘               │
│                                   ▼                                         │
│                     ┌───────────────────────────┐                           │
│                     │  Three-pane tabbed window  │                           │
│                     │  (main_window.py, synced)  │                           │
│                     └───────────────────────────┘                           │
│                                                                             │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Implementation Status

Status reflects the shipped `apps/romiigs/` tree (~74.5k Python LOC; **~1,260 test
functions** across the romiigs suite, gated in the toolchain's 201/201 ctest via
`romiigs_core` + `romiigs_gui`; measured 2026-07-13).

### Shipped

- [x] Hex view with virtual scrolling, region-aware coloring, edit + undo/redo
      (`editor/hex_view.py`)
- [x] 65816 disassembly with M/X flag tracking, auto-comments, branch follow, and
      `.asm` export (`editor/disasm_view.py`, `core/disasm.py`, `core/source_export.py`)
- [x] Memory map, multi-bank, color-coded, region legend (`memory_map/map_widget.py`,
      `widgets/region_legend.py`)
- [x] Entry Point Navigator + Function Browser (`widgets/entry_navigator.py`,
      `widgets/function_browser.py`)
- [x] Region detection engine: 6 heuristic detectors with a priority-merge model
      (`core/detection_engine.py`, `core/detectors/`, `core/region_map.py`)
- [x] Structure Inspector with 7 built-in structures + user JSON
      (`widgets/structure_inspector.py`, `core/structure_defs.py`)
- [x] Cross-reference / call graph / dependency graph (`core/xref.py`,
      `widgets/call_graph.py`, `widgets/dependency_graph.py`)
- [x] Hardware register decode via auto-comments and tooltips (`core/hw_registers.py`)
- [x] ROM comparison / diff, component-aware (`comparison/diff_view.py`,
      `core/diff_engine.py`)
- [x] Patch generation: **IPS + BPS** export (`core/patch_engine.py`,
      `core/patch_formats.py`)
- [x] Round-trip validation panel — size/opcode-consistency today
      (`RoundTripValidator.ENCODES_OPERANDS = False`); operand-level, `asmiigs`-backed
      re-encode is planned (`core/roundtrip_validator.py`, `widgets/validation_panel.py`)
- [x] Source correlation view (`widgets/source_correlation.py`)
- [x] AI-assisted annotation via Ollama, accept/edit/reject review, per-checksum
      persistence (`core/ai_annotation*.py`, `widgets/annotation_panel.py`)
- [x] Search (hex/ASCII, case options) and instruction pattern search
      (`core/pattern_search.py`)
- [x] Bookmarks and user annotations (`core/bookmarks.py`, `core/annotations.py`)
- [x] Toolchain integration: build / pack / bank-layout / export panels
      (`ui/toolchain/`, `widgets/packer_panel.py`, `widgets/bank_layout_editor.py`)

### Planned (not yet built)

- [ ] **Plugin framework** — designed but not implemented. There is no
      `romiigs.plugins` package in the tree today; capabilities once described as
      "built-in plugins" (signature scan, string find, checksum, IPS/BPS, region
      detect) now ship **directly in the core** (e.g. IPS/BPS were promoted out of the
      former `plugins/builtin/` into `core/patch_formats.py`). See the proposed
      architecture in [PLUGIN_DEVELOPER_GUIDE.md](PLUGIN_DEVELOPER_GUIDE.md).

## See Also

- [AI_SETUP_GUIDE.md](AI_SETUP_GUIDE.md) — configure Ollama for AI-assisted annotation
- [PLUGIN_DEVELOPER_GUIDE.md](PLUGIN_DEVELOPER_GUIDE.md) — proposed (not-yet-built) plugin framework
- [TROUBLESHOOTING.md](TROUBLESHOOTING.md) — common issues
- [`apps/romiigs/README.md`](../../apps/romiigs/README.md) — feature list, CLI tools, and status metrics
- [`docs/api/toolbox/`](../api/toolbox/) — owned toolbox reference set surfaced in the Docs viewer

---
*UI Design doc version: 1.2 — describes romiigs shipped in Rosetta toolchain v3.0.0*
*Last updated: 2026-07-13*
