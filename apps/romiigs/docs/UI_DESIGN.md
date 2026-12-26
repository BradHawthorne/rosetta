# romiigs UI Design

> **Document status.** This is a UX *design* specification for the romiigs ROM
> explorer shipped with Project Rosetta (v3.0.0). It captures the intended
> information architecture and view concepts; the *Implementation Priority*
> section at the end tracks what is **shipping** versus **planned**. The running
> application realizes these concepts as a three-pane tabbed workbench rather
> than discrete top-level "modes" — see *Relationship to the shipped UI* below
> and the authoritative [README.md](README.md).

## Design Philosophy

**Reference-driven interface.** Every visualization and interaction in romiigs
corresponds to knowledge in the **owned reference corpus** — the Markdown
(`*.md`) toolbox, GS/OS, ROM, and hardware documentation that lives at the
Rosetta repo root under `docs/`. romiigs consumes **only `*.md`** at runtime and
resolves the corpus **CWD-independently** through the marker-based repo-root walk
in `core/paths.py` (`find_repo_root` / `find_docs_base` / `find_toolbox_docs`,
which climb upward from the package until they reach the directory containing the
`docs/api/toolbox` marker). This replaced an earlier fixed `parents[N]` count
that was off-by-one for the double-nested package layout and silently loaded an
empty corpus. The reference set defines what is important; the UI makes it
explorable and cross-links it to the bytes of a loaded ROM.

The corpus directories consumed at runtime are:

- `docs/api/toolbox/` — toolbox API reference
- `docs/api/gsos/` — GS/OS component reference
- `docs/rom/` — ROM bank / memory-map / boot-sequence knowledge
- `docs/hardware/` — I/O registers and undocumented hardware behavior
- `docs/reference/` — supplementary GS reference material

## Information Architecture

### From Documentation → To UI

| Documentation Element | UI Component | Interaction |
|----------------------|--------------|-------------|
| Memory Map (addresses) | Memory Map Widget | Click to navigate, hover for details |
| Entry Points | Entry Point Navigator | Jump to address, show calling convention |
| Data Structures | Structure Inspector | Overlay on hex view, field highlighting |
| Hardware Registers | Register Viewer | Live decode, bit field breakdown |
| Cross-References | Xref Browser | Call graph, who calls/called by |
| Code Annotations | Disasm Annotations | Inline comments from MD |
| ASCII Diagrams | Architecture View | Interactive system diagrams |
| Validation Signatures | Validation Panel | Pass/fail checks, diff highlighting |

## Relationship to the shipped UI

The conceptual "modes" below are realized in the shipped PySide6 window
(`ui/main_window.py`) as a **three-pane tabbed workbench**, not as separate
top-level modes:

- **Left pane (navigation):** `ROM` tree, `Entry` (entry-point navigator),
  `Funcs` (function browser), `Deps` (dependency graph), `Calls` (call graph),
  `Info` (dashboard).
- **Center pane (content):** `Hex` and `Disasm` (each stacked over a Ctrl+F
  search bar), plus `Source` (a text editor with a Ctrl+F Find action).
- **Right pane (analysis):** `Progress`, `Source` (correlation), `Docs`,
  `Structure`, `AI` (opt-in annotation), `Validate`, `Patch`, `Constraints`,
  `Variants`, `Build`, `Pack`, `Layout`, `Export`.

Each mockup that follows maps onto one or more of these tabs; the mockups are
idealized layouts, not literal screenshots of the current window.

## View Modes

### 1. Archaeology Mode (Default)
For exploring and understanding ROM structure.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs - Archaeology Mode                                    [─][□][×]│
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
│ │   ...            │ │ [Hex] [Disasm] [Structure] [Annotated]               ││
│ └──────────────────┘ │                                                      ││
│                      │ BASIC_ENTRY:                     ; Serial/Serial.md  ││
│ ┌─ Info Panel ─────┐ │ $FF0000  4C 0C 00  JMP  $000C   ; -> MAIN_DISPATCH  ││
│ │ Component: Serial│ │ PASCAL_ENTRY:                                        ││
│ │ Size: 4,096 bytes│ │ $FF0003  4C 65 01  JMP  $0165   ; Pascal protocol   ││
│ │ ROM3=ROM4: Yes   │ │ EXT_ENTRY:                      ; (removed in P12)  ││
│ │                  │ │ $FF0006  4C 52 07  JMP  $0752   ; Extended calls    ││
│ │ Entry Points: 4  │ │ ATDEQ_ENTRY:                                         ││
│ │ Data Structs: 2  │ │ $FF0009  4C CA 0A  JMP  $0ACA   ; AppleTalk dequeue ││
│ │ Xrefs In: 12     │ │ MAIN_DISPATCH:                                       ││
│ │ Xrefs Out: 8     │ │ $FF000C  5A        PHY                               ││
│ │                  │ │ $FF000D  48        PHA                               ││
│ │ [View Doc]       │ │ $FF000E  8E F8 07  STX  $07F8                        ││
│ └──────────────────┘ └──────────────────────────────────────────────────────┘│
├─────────────────────────────────────────────────────────────────────────────┤
│ $FF0000 │ Serial Driver │ BASIC_ENTRY │ JMP $000C                           │
└─────────────────────────────────────────────────────────────────────────────┘
```

### 2. Comparison Mode
For analyzing differences between ROM versions.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs - Comparison Mode: ROM3 vs ROM4                       [─][□][×]│
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Diff Summary ───┐ ┌─ Side-by-Side ──────────────────────────────────────┐│
│ │                  │ │ ROM3                    │ ROM4                      ││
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
│ │   Slot ROMs      │ │ ROM3: 8,704 bytes │ ROM4: 8,704 bytes               ││
│ │   Autostart      │ │ Differences: 8,054 bytes (92.5% changed)            ││
│ │                  │ │                                                      ││
│ └──────────────────┘ │ Analysis: Major rewrite - likely bug fixes for      ││
│                      │ 3.5" drive timing and error handling.               ││
│ ┌─ Patch Gen ──────┐ │                                                      ││
│ │ Format: [IPS ▼]  │ │ Key Changes:                                         ││
│ │ Direction:       │ │ - New seek velocity table                           ││
│ │ [ROM3→ROM4]      │ │ - Revised error retry logic                         ││
│ │                  │ │ - Updated track format code                         ││
│ │ [Generate Patch] │ └──────────────────────────────────────────────────────┘│
│ └──────────────────┘                                                        │
└─────────────────────────────────────────────────────────────────────────────┘
```

### 3. Validation Mode
Round-trip check: disassemble a region, reassemble it, and confirm every byte
reproduces the loaded ROM (the `Validate` tab, `core/roundtrip_validator.py`).

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs - Validation (Round-Trip)                             [─][□][×]│
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Round-Trip Status ──────────────────────────────────────────────────────┐│
│ │ ROM: ROM03 (256KB)   │   Region: Serial ($FF0000-$FF0FFF)                 ││
│ │ disassemble → reassemble → byte-compare against the loaded ROM           ││
│ │ Result: 4,088 / 4,096 bytes reproduced (99.8%)  ·  8 bytes differ        ││
│ └──────────────────────────────────────────────────────────────────────────┘│
│                                                                             │
│ ┌─ Region Checks ──────┐ ┌─ Mismatch Detail ───────────────────────────────┐│
│ │ ✓ Vector table       │ │ Address   ROM byte  Reassembled  Cause          ││
│ │ ✓ Entry dispatch     │ ├───────────────────────────────────────────────────┤│
│ │ ⚠ Serial (99.8%)     │ │ $FF0ED5   D5 0E     D0 0E    operand-size guess  ││
│ │ ⊘ AD3.5 (skipped)    │ │ $FF0EE5   E5 0E     E0 0E    operand-size guess  ││
│ │ ⊘ SmartPort (skip)   │ │ $FF0EF5   F5 0E     F0 0E    operand-size guess  ││
│ │ ⊘ Monitor  (skipped) │ │ ...                                              ││
│ │                      │ │ These bytes sit in a region classified as CODE   ││
│ │ Legend:              │ │ that is really a data table. Reclassify the      ││
│ │  ✓ pass  ⚠ warn      │ │ region (or pin the m/x width) and the round-trip ││
│ │  ⊘ skip  ✗ fail      │ │ closes to 100%.                                  ││
│ └──────────────────────┘ └──────────────────────────────────────────────────┘│
│ ┌─ Notes ──────────────────────────────────────────────────────────────────┐│
│ │ Round-trip validation is a disassembler-accuracy gate: every byte the    ││
│ │ tool decodes must reassemble to the identical ROM byte. It is driven      ││
│ │ solely by the loaded ROM and its region map — it consults no external    ││
│ │ source tree, so a mismatch always points at a region-classification or   ││
│ │ operand-width decision inside romiigs, never at an outside source.        ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 4. Structure Mode
For exploring data structures at cursor position.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs - Structure Mode                                      [─][□][×]│
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Structure Selector ─┐ ┌─ Hex with Structure Overlay ────────────────────┐│
│ │ ▼ Serial Structures  │ │                                                  ││
│ │   SCC_Channel_Block │ │ $E11DD8  ┌─ Queue Structure (RxQueue1) ────────┐ ││
│ │   Queue_Structure    │ │          │ QBASE:  00 1E E1 00  → $E11E00     │ ││
│ │   Baud_Rate_Entry    │ │          │ QBLEN:  00 01        → 256 bytes   │ ││
│ │ ▼ SmartPort Structs  │ │          │ QHEAD:  45 00        → offset $45  │ ││
│ │   Device_Info_Block  │ │          │ QTAIL:  47 00        → offset $47  │ ││
│ │   Parameter_Block    │ │          └────────────────────────────────────┘ ││
│ │ ▼ Monitor Structs    │ │                                                  ││
│ │   Interrupt_Vector   │ │ Bytes in queue: 2                                ││
│ │   Battery_RAM        │ │ Buffer fullness: 0.8%                            ││
│ │                      │ │                                                  ││
│ └──────────────────────┘ └──────────────────────────────────────────────────┘│
│                                                                             │
│ ┌─ Structure Definition ───────────────────────────────────────────────────┐│
│ │ Queue_Structure (8 bytes)                    From: Serial/Serial.md      ││
│ │ ┌────────────────────────────────────────────────────────────────────┐   ││
│ │ │ Offset │ Size │ Name  │ Type   │ Description                       │   ││
│ │ ├────────┼──────┼───────┼────────┼───────────────────────────────────┤   ││
│ │ │ $00    │ 2    │ QBASE │ Ptr    │ Buffer start address              │   ││
│ │ │ $02    │ 2    │ QBLEN │ Word   │ Buffer size in bytes              │   ││
│ │ │ $04    │ 2    │ QHEAD │ Word   │ Consumer read offset              │   ││
│ │ │ $06    │ 2    │ QTAIL │ Word   │ Producer write offset             │   ││
│ │ └────────────────────────────────────────────────────────────────────┘   ││
│ │                                                                          ││
│ │ Ring Buffer Logic:                                                       ││
│ │   Full:  (QTAIL + 1) MOD QBLEN == QHEAD                                  ││
│ │   Empty: QTAIL == QHEAD                                                  ││
│ │   Count: (QTAIL - QHEAD + QBLEN) MOD QBLEN                               ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 5. Hardware Mode
For exploring hardware register access.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs - Hardware Mode                                       [─][□][×]│
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Hardware Blocks ────┐ ┌─ Register Map ──────────────────────────────────┐│
│ │ ▼ SCC (Z8530)        │ │ Z8530 SCC - Serial Communications Controller    ││
│ │   Channel A (Port 2) │ │                                                  ││
│ │   Channel B (Port 1) │ │ Port 1 (Modem) - Channel B                       ││
│ │ ▼ IWM/SWIM           │ │ ┌────────┬──────────┬─────────────────────────┐  ││
│ │   Phase Lines        │ │ │ Addr   │ Register │ Current Code Access     │  ││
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
│ │ Address: $C039 (after selecting WR5)     From: docs/hardware/iigs (SCC)  ││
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
│ │   └────────────────────────────── Tx bits: 00=5, 01=7, 10=6, 11=8        ││
│ │   └────────────────────────────── DTR                                    ││
│ │                                                                          ││
│ │ Code References:                                                         ││
│ │   $FF0234: LDA #$68  ; Tx enable, 8 bits, DTR high                       ││
│ │   $FF0567: LDA #$60  ; Tx enable, 8 bits, DTR low                        ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 6. Cross-Reference Mode
For exploring call relationships.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs - Cross-Reference Mode                                [─][□][×]│
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Call Graph ─────────────────────────────────────────────────────────────┐│
│ │                                                                          ││
│ │                    ┌──────────────┐                                      ││
│ │                    │ BASIC PR#1   │                                      ││
│ │                    └──────┬───────┘                                      ││
│ │                           │ JSL                                          ││
│ │                           ▼                                              ││
│ │    ┌──────────────────────────────────────┐                              ││
│ │    │         BASIC_ENTRY ($FF0000)        │                              ││
│ │    └──────────────────┬───────────────────┘                              ││
│ │                       │ JMP                                              ││
│ │                       ▼                                              ││
│ │    ┌──────────────────────────────────────┐                              ││
│ │    │       MAIN_DISPATCH ($FF000C)        │                              ││
│ │    └───┬──────────────┬───────────────┬───┘                              ││
│ │        │              │               │                                  ││
│ │        ▼              ▼               ▼                                  ││
│ │   ┌─────────┐   ┌──────────┐   ┌───────────┐                             ││
│ │   │GET_SLOT │   │INIT_SERIAL│   │WRITE_CHAR │                             ││
│ │   │$FF073C  │   │$FF0160   │   │$FF0280    │                             ││
│ │   └─────────┘   └────┬─────┘   └─────┬─────┘                             ││
│ │                      │               │                                   ││
│ │                      ▼               ▼                                   ││
│ │                ┌──────────┐   ┌───────────┐                              ││
│ │                │SET_BAUD  │   │WAIT_TX    │                              ││
│ │                │$FF0360   │   │$FF02B0    │                              ││
│ │                └──────────┘   └───────────┘                              ││
│ │                                                                          ││
│ └──────────────────────────────────────────────────────────────────────────┘│
│                                                                             │
│ ┌─ Xref Table: MAIN_DISPATCH ($FF000C) ────────────────────────────────────┐│
│ │ Called By (3):                    │ Calls (8):                           ││
│ │ ├─ $FF0000 BASIC_ENTRY  (JMP)     │ ├─ $FF073C GET_SLOT_BASE (JSR)       ││
│ │ ├─ $FFC100 C1XX_ENTRY   (JSL)     │ ├─ $FF0C2A SETUP_CHANNEL (JSR)       ││
│ │ └─ $FFC200 C2XX_ENTRY   (JSL)     │ ├─ $FF0160 INIT_SERIAL   (JSR)       ││
│ │                                   │ ├─ $FF0280 WRITE_CHAR    (JSR)       ││
│ │                                   │ ├─ $CEFC   TOOLBOX_CALL  (JSR)       ││
│ │                                   │ └─ ...                               ││
│ └──────────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

### 7. Documentation Mode
For viewing/editing MD documentation alongside code.

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ romiigs - Documentation (Docs tab)                            [─][□][×]│
├─────────────────────────────────────────────────────────────────────────────┤
│ ┌─ Corpus Tree ────────┐ ┌─ Markdown Viewer ───────────────────────────────┐│
│ │ ▼ docs/api/toolbox   │ │ # Serial — Apple IIGS Serial Firmware           ││
│ │   QUICKDRAW.md       │ │                                                  ││
│ │ ▼ docs/api/gsos      │ │ ## Purpose and Role in the System               ││
│ │   GS.OS.md           │ │                                                  ││
│ │ ▼ docs/rom           │ │ The Serial firmware provides RS-232 serial      ││
│ │   ROM_MEMORY_MAP.md  │ │ communication for the Apple IIGS through the    ││
│ │   ▼ bank_ff          │ │ built-in Zilog Z8530 SCC...                     ││
│ │     Serial.md  ←     │ │                                                  ││
│ │ ▼ docs/hardware      │ │ ## Architecture                                  ││
│ └──────────────────────┘ │                                                  ││
│                          │ ```                                              ││
│ ┌─ Linked Code ────────┐ │ ┌────────────────────────────────────────────┐  ││
│ │ Entry Points:        │ │ │     Applications / ProDOS / GS/OS          │  ││
│ │ • BASIC_ENTRY  →     │ │ │                                            │  ││
│ │ • PASCAL_ENTRY →     │ │ │  PR#1/IN#1 ─► BASIC    Pascal ─► Pascal   │  ││
│ │ • EXT_ENTRY    →     │ │ └────────────────────────────────────────────┘  ││
│ │                      │ │ ```                                              ││
│ │ Data Structures:     │ │                                                  ││
│ │ • Queue_Structure →  │ │ romiigs consumes only *.md from the corpus at   ││
│ │ • SCC_Channel    →   │ │ runtime; the tree above is the loaded corpus.   ││
│ │                      │ │                                                  ││
│ │ [Sync with Code]     │ │                                                  ││
│ └──────────────────────┘ └──────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────────┘
```

## Widget Specifications

### Memory Map Widget (Enhanced)

From documentation memory maps:
```
Features:
- Component regions from MD definitions
- Hover shows: name, size, description, doc link
- Click navigates to address
- Right-click: "View Documentation", "Disassemble", "Compare"
- Zoom to byte level or bank level
- Overlay mode: show validation status (green=match, red=diff)
- Animation: show code execution path
```

### Entry Point Navigator

From documentation entry point tables:
```
┌─ Entry Points ────────────────────────────────────────────┐
│ Component: Serial                          [Filter: ___] │
├───────────┬──────────┬────────────────────────────────────┤
│ Address   │ Name     │ Calling Convention                 │
├───────────┼──────────┼────────────────────────────────────┤
│ $FF0000   │ BASIC    │ A=char, X=slot                     │
│ $FF0003   │ PASCAL   │ A=cmd, X=slot                      │
│ $FF0006   │ EXT      │ A=func, XY=params                  │
│ $FF0009   │ ATDEQ    │ (internal)                         │
└───────────┴──────────┴────────────────────────────────────┘
│ [Jump] [View Doc] [Show Callers] [Show Callees]          │
└───────────────────────────────────────────────────────────┘
```

### Structure Inspector

From documentation data structures:
```
┌─ Structure: Queue_Structure @ $E11DD8 ────────────────────┐
│                                                           │
│  ┌─────────┬─────────┬─────────┬─────────┐               │
│  │ QBASE   │ QBLEN   │ QHEAD   │ QTAIL   │               │
│  │ 00 1E   │ 00 01   │ 45 00   │ 47 00   │               │
│  │ E1 00   │         │         │         │               │
│  └────┬────┴────┬────┴────┬────┴────┬────┘               │
│       │         │         │         │                     │
│       ▼         ▼         ▼         ▼                     │
│   $E11E00    256 B     offs 69   offs 71                 │
│   (buffer)   (size)    (read)    (write)                 │
│                                                           │
│ Computed: 2 bytes queued (0.8% full)                     │
│                                                           │
│ [Jump to Buffer] [View Definition] [Watch]               │
└───────────────────────────────────────────────────────────┘
```

### Hardware Register Viewer

From documentation hardware tables:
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
│ Code setting this value:                                  │
│   $FF0234: LDA #$68                                       │
│   $FF0237: STA SCCCMD                                     │
└───────────────────────────────────────────────────────────┘
```

### Annotation Overlay

For the disassembly view, annotations are pulled from the owned `*.md` corpus:
```
Source: docs/rom/bank_ff/components/Serial/Serial.md  (owned reference corpus)

$FF000C  5A         PHY                  ; Save Y for AppleTalk check
$FF000D  48         PHA                  ; Save character to output
$FF000E  8E F8 07   STX  $07F8           ; Store slot in SESSION
$FF0011  20 3C 07   JSR  $073C           ; GET_SLOT_BASE: Get SCC addr
                                         ; Returns: X = SCC offset
                                         ;          $E10082,X = SCC cmd
$FF0014  BF 82 00   LDA  $E10082,X       ; Read SCC status (RR0)
         E1                              ; Check AppleTalk ownership
```

## Data Flow

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                         romiigs Data Flow                              │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                             │
│  ┌──────────────┐     ┌──────────────┐     ┌──────────────┐                │
│  │ ROM Binary   │     │ Reference    │     │ Validation   │                │
│  │ (.bin file)  │     │ Corpus (*.md)│     │ Signatures   │                │
│  └──────┬───────┘     └──────┬───────┘     └──────┬───────┘                │
│         │                    │                    │                         │
│         ▼                    ▼                    ▼                         │
│  ┌─────────────────────────────────────────────────────────┐               │
│  │                    romiigs Core                     │               │
│  │  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐      │               │
│  │  │ Disassembler│  │ MD Parser   │  │ Validator   │      │               │
│  │  │ (65816)     │  │ (Annotations)│  │ (Checksums) │      │               │
│  │  └──────┬──────┘  └──────┬──────┘  └──────┬──────┘      │               │
│  │         │                │                │              │               │
│  │         └────────────────┼────────────────┘              │               │
│  │                          │                               │               │
│  │                          ▼                               │               │
│  │              ┌───────────────────────┐                   │               │
│  │              │   Unified Data Model   │                   │               │
│  │              │  - Addresses          │                   │               │
│  │              │  - Instructions       │                   │               │
│  │              │  - Annotations        │                   │               │
│  │              │  - Structures         │                   │               │
│  │              │  - Xrefs              │                   │               │
│  │              │  - Validation Status  │                   │               │
│  │              └───────────┬───────────┘                   │               │
│  └──────────────────────────┼───────────────────────────────┘               │
│                             │                                               │
│         ┌───────────────────┼───────────────────┐                           │
│         │                   │                   │                           │
│         ▼                   ▼                   ▼                           │
│  ┌─────────────┐     ┌─────────────┐     ┌─────────────┐                   │
│  │  Hex View   │     │ Disasm View │     │ Memory Map  │                   │
│  │  + Overlay  │     │ + Annotate  │     │ + Navigate  │                   │
│  └─────────────┘     └─────────────┘     └─────────────┘                   │
│         │                   │                   │                           │
│         └───────────────────┴───────────────────┘                           │
│                             │                                               │
│                             ▼                                               │
│                   ┌─────────────────┐                                       │
│                   │  User Interface  │                                       │
│                   │  (Synchronized)  │                                       │
│                   └─────────────────┘                                       │
│                                                                             │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Implementation Priority

Status legend: **✓ shipping** (present in `ui/` and wired into the window) ·
**◑ core-only** (capability lives in `core/`, not yet surfaced in the UI) ·
**○ planned** (design only).

### Phase 1: Core Views — ✓ shipping
- ✓ Hex view with scrolling and a Ctrl+F search bar (`Hex` tab)
- ✓ Disassembly view with search bar (`Disasm` tab)
- ✓ Memory Map with components (multi-bank, color-coded; `ui/memory_map/`)
- ✓ Entry-point navigator + function browser (`Entry` / `Funcs` tabs)

### Phase 2: Reference Integration — ✓ shipping
- ✓ Markdown reference parser (`core/toolbox_md_parser.py`, `core/annotations.py`)
- ✓ Documentation viewer (`Docs` tab, `ui/widgets/doc_viewer.py`)
- ✓ Structure inspector (`Structure` tab, `ui/widgets/structure_inspector.py`)
- ✓ Opt-in AI annotation, **Ollama**-only backend — cloud model
  (`gemini-3-flash-preview:cloud`) by default, local optional (`AI` tab; disabled
  by default)

### Phase 3: Analysis Tools
- ✓ Cross-reference builder (`core/xref.py`)
- ✓ Call graph + dependency graph (`Calls` / `Deps` tabs)
- ✓ Round-trip validation panel (`Validate` tab, `core/roundtrip_validator.py`)
- ◑ Hardware-register model (`core/hw_registers.py`, `core/hw_protocols.py`) —
  decoded register data exists; no dedicated register-decoder view yet

### Phase 4: Comparison & Validation — ✓ shipping
- ✓ ROM diff engine (`core/diff_engine.py`) + side-by-side (`ui/comparison/`)
- ✓ Patch generation — **IPS and BPS** export (`core/patch_formats.py`,
  `core/patch_engine.py`, `Patch` tab)
- ✓ Source-correlation view (`Source` tab, `ui/widgets/source_correlation.py`)
- ✓ Per-chip flash split / deploy (`romiigs-cli deploy`, `Pack` / `Export` tabs)

### Phase 5: Advanced Features
- ✓ Hex / disassembly search (hex, ASCII, case sensitivity)
- ◑ Instruction-pattern search (`core/pattern_search.py`) — core only, not yet
  wired into the disassembly view
- ◑ User bookmarks + comments (`core/bookmarks.py`) — persisted per ROM
  checksum; UI surfacing pending
- ✓ Source export (`core/source_export.py`) + OpenROM-GS / ROM5 packing
  (`Pack` / `Export` tabs)
- ○ Plugin system — **design only, not implemented** (there is no
  `romiigs.plugins` package; the six proposed "plugins" ship as core
  capabilities). See [PLUGIN_DEVELOPER_GUIDE.md](PLUGIN_DEVELOPER_GUIDE.md).

---
*UI Design Version: 1.2*
*Last Updated: 2026-07-14*
*romiigs ships with Project Rosetta v3.0.0; facts here are grounded against the
live source tree. See [README.md](README.md) for the authoritative capability
summary.*
