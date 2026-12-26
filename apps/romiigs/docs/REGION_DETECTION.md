# Region Detection System

This document explains romiigs's region-classification system, which labels every
byte of a ROM as code, data, string, table, pointer, structure, fill, header, or
vector. Region classification is the foundation for content-aware exploration:
the disassembler, hex view, and memory map all consult it to decide how to render
each byte.

Region detection lives in the `romiigs.core` package (`region_map.py`,
`detection_engine.py`, `region_loader.py`, and `core/detectors/`). It is a library
consumed by the PySide6 GUI; the `romiigs-cli` command-line tool
(`info` / `peek` / `slice` / `compare` / `signatures` / `deploy`) does not expose
a region subcommand of its own.

## Overview

The system provides:

- Automatic (heuristic) detection of code vs. data regions.
- Merging of several classification **sources**, resolved by a priority order.
- Support for manual, persisted user overrides.
- Integration with the disassembly, hex, and memory-map views.

Two mechanisms cooperate:

1. **The auto-detection engine** (`DetectionEngine`) runs six heuristic detectors
   over the raw bytes. Every region it produces carries the lowest-authority
   source, `AUTO_DETECTED`.
2. **Authoritative source loaders** (`RegionLoader`) and interactive editing add
   higher-authority regions from JSON ROM definitions, listing files, Markdown
   reference documents, and the user. When two regions overlap, the higher
   `RegionSource` priority wins (see below).

All regions accumulate into a single `RegionMap`, which the UI reads.

## Architecture

### Region sources and priority

A region's authority is its `RegionSource` (`core/region_map.py`). Higher numeric
value wins on overlap. The engine defines seven levels:

```
Priority  RegionSource      Origin                                            Status
──────────────────────────────────────────────────────────────────────────────────────
  60      USER_OVERRIDE     Interactive "Mark as…" edits in the GUI;          shipped
                            persisted to ~/.romiigs/region_maps/{md5}.json
                            (region_storage.py, keyed by ROM MD5 prefix).
  50      LISTING_FILE      Symbols/labels parsed from .lst/.listing files    shipped
                            (lst_parser.py → RegionLoader.load_from_listing).
  45      AI_ANNOTATION     Reserved priority slot. The shipped opt-in Ollama reserved
                            assist annotates code with names/comments
                            (metadata); it does not yet emit region-type
                            classifications of its own.
  40      JSON_DEFINITION   Component / bank boundaries from                   shipped
                            resources/rom_definitions/*.json (rom_definitions.py
                            → RegionLoader.load_from_rom_definition).
  30      ANNOTATION        Components, entry points, vectors, and data        shipped
                            structures parsed from Markdown reference docs
                            (annotations.py → RegionLoader.load_from_annotations).
  20      PLUGIN            Reserved priority slot for third-party detector    reserved
                            plugins (see PLUGIN_DEVELOPER_GUIDE.md); the engine
                            ships no plugin loader today.
  10      AUTO_DETECTED     The six built-in heuristic detectors               shipped
                            (detection_engine.py).
```

`PLUGIN` (20) and `AI_ANNOTATION` (45) are defined priority slots that are not yet
wired to emit regions; they are documented here so the resolution order is complete.

> **Reference loading is CWD-independent.** JSON ROM definitions and the Markdown
> reference corpus are resolved relative to the installed package (and, for the
> shared docs tree, by a marker-based repo-root walk in `core/paths.py`), not by a
> fragile parent-count or the process working directory. Running from any
> directory loads the same corpus.

### Priority resolution on overlap

`RegionMap.add_region(..., allow_overlap=True)` compares the new region's source
priority against every region it overlaps. The higher-priority region keeps the
contested bytes; the lower-priority region is split around it (its non-overlapping
fragments are preserved). On an exact tie, the newly added region wins.

```
┌─────────────────────────────────────────────────────────────────────┐
│                      Priority Resolution                             │
│                                                                      │
│  When regions overlap, higher priority wins:                         │
│                                                                      │
│  USER_OVERRIDE (60)  ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓       │
│  LISTING_FILE (50)   ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░       │
│  AI_ANNOTATION (45)  ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░  (rsvd)│
│  JSON_DEFINITION(40) ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░       │
│  ANNOTATION (30)     ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░░░░░░░       │
│  PLUGIN (20)         ▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░  (rsvd)│
│  AUTO_DETECTED (10)  ▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░       │
│                                                                      │
└─────────────────────────────────────────────────────────────────────┘
```

### End-to-end data flow

```
┌──────────────────────────────────────────────────────────────────────────────┐
│                            ROM file loaded (raw bytes)                         │
└──────────────────────────────────────────────────────────────────────────────┘
                │                                          │
                ▼                                          ▼
┌────────────────────────────────┐        ┌───────────────────────────────────┐
│   Authoritative sources        │        │   Auto-detection engine           │
│   (RegionLoader + editing)     │        │   (DetectionEngine)               │
│                                │        │                                   │
│  USER_OVERRIDE  (60)           │        │   Six heuristic detectors, all    │
│  LISTING_FILE   (50)           │        │   emitting AUTO_DETECTED (10):    │
│  JSON_DEFINITION(40)           │        │     vector → fill → string →      │
│  ANNOTATION     (30)           │        │     code → table → pointer        │
└────────────────┬───────────────┘        └────────────────┬──────────────────┘
                 │                                          │
                 └──────────────────┬───────────────────────┘
                                    ▼
                 ┌──────────────────────────────────────────┐
                 │   RegionMap  (priority-resolved merge)    │
                 │   sorted, non-overlapping regions         │
                 └──────────────────┬───────────────────────┘
                                    ▼
      ┌──────────────────┬───────────────────┬─────────────────────────┐
      │ Disassembly view │ Hex view          │ Memory-map / region list│
      │ CODE→instructions│ colour by type    │ type, size, source,     │
      │ DATA→DC.B/DC.W/… │ tooltip: type,    │ label; click to navigate│
      │ STRING→DC.B "…"  │ source, label     │                         │
      └──────────────────┴───────────────────┴─────────────────────────┘
```

## The auto-detection engine

`DetectionEngine` (`core/detection_engine.py`) runs the six built-in
`BaseDetector` subclasses in ascending **execution order** (the detector's
`priority` property, `0` = first; distinct from the `RegionSource` merge priority
above). Every detector emits regions with source `AUTO_DETECTED`, so cross-detector
overlaps resolve by execution order — the earlier, more authoritative detector
seeds the map and later detectors fill the gaps.

```
Order  Detector          Class            Emits
────────────────────────────────────────────────────────────────────────
  10   vector            VectorDetector   VECTOR
  20   fill              FillDetector     FILL
  30   string            StringDetector   STRING_ASCII / _HIGH / _PASCAL / _C
  40   code              CodeDetector     CODE
  60   table             TableDetector    TABLE_JUMP
  70   pointer           PointerDetector  POINTER
```

The heuristic `table` and `pointer` detectors emit only `TABLE_JUMP` and
`POINTER`. The finer `TABLE_DATA` and `POINTER_TABLE` classifications exist as
region types (see below) but no detector emits them — they arise only from
manual "Mark as…" overrides. `TABLE_DISPATCH` (like `HEADER`) is a defined,
rendered region type with no current production path — no detector, loader, or
Mark-as menu emits it.

If `entry_points` are not supplied, the engine seeds the `CodeDetector` from any
pre-existing `CODE` regions in the map (e.g. those loaded from listing files or
JSON definitions), so authoritative sources feed the heuristic code trace.

## Region types

`RegionType` (`core/region_map.py`) defines 19 classifications. Colours below are
illustrative; the exact palette is theme-dependent (`ui/themes.py`).

```
RegionType              Colour      Description
───────────────────────────────────────────────────────────────────────
CODE                    Blue        65816 executable instructions
DATA_BYTE               Green       Byte array (DC.B)
DATA_WORD               Cyan        Word array (DC.W)
DATA_LONG               Cyan        Long array (DC.L, 24-bit)
DATA_DWORD              Cyan        Double-word array (32-bit)
STRING_ASCII            Yellow      7-bit ASCII text
STRING_HIGH             Yellow      High-bit ASCII (Apple format)
STRING_PASCAL           Yellow      Length-prefixed string
STRING_C                Yellow      Null-terminated string
TABLE_JUMP              Orange      Jump table (JMP/JSR targets)
TABLE_DISPATCH          Orange      Tool dispatch table
TABLE_DATA              Orange      Generic data table
POINTER                 Purple      Single pointer
POINTER_TABLE           Purple      Array of pointers
STRUCTURE               Magenta     Structured data (known layout)
FILL                    Gray        Fill / padding run
HEADER                  White       ROM header / metadata
VECTOR                  Red         CPU vectors (reset, IRQ, etc.)
UNKNOWN                 Dark Gray   Unclassified
```

`STRUCTURE` is produced only by authoritative source loaders (`RegionLoader`),
not by the heuristic detectors. `HEADER` is a defined, rendered region type with
no current production path — no detector or loader emits it (component signatures
load as `CODE`, not `HEADER`).

## Auto-detection heuristics

### Code detection (recursive descent)

`CodeDetector` does not score bytes; it performs **recursive-descent disassembly**
from known entry points and marks every reachable byte as `CODE`.

```
┌────────────────────────────────────────────────────────────────────┐
│                    Code Detection Algorithm                         │
│                                                                     │
│  1. Seed a work queue with entry points:                           │
│     ├── Supplied entry_points (component entries, listing labels)  │
│     │     — assumed native, 16-bit A/X (M=0, X=0, E=0)            │
│     └── CPU vectors read from $FFFC/$FFFA/$FFFE (RESET/NMI/IRQ)    │
│           — targets entered in emulation mode (M=1, X=1, E=1)      │
│                                                                     │
│  2. Pop an address; disassemble one instruction.                   │
│     └── M/X/E flags travel with each queue entry, so operand       │
│         sizes stay correct across REP/SEP/XCE on every path.       │
│                                                                     │
│  3. Follow control flow:                                            │
│     ├── Branches (BEQ, BNE, …) → queue both taken and fall-through │
│     ├── Calls  (JSR, JSL)      → queue target and return address   │
│     ├── Jumps  (JMP, JML, BRA) → queue target, end the block       │
│     └── RTS/RTL/RTI/STP        → end the block                     │
│                                                                     │
│  4. A visited set keyed by (addr, M, X, E) prevents re-walking the │
│     same address in the same flag context; a max-instruction cap   │
│     (default 500,000) bounds pathological ROMs.                    │
│                                                                     │
│  5. Contiguous visited bytes become CODE regions.                  │
│                                                                     │
└────────────────────────────────────────────────────────────────────┘
```

### String detection

`StringDetector` (minimum length 4 by default) scans for four string shapes:

```
┌────────────────────────────────────────────────────────────────────┐
│                    String Detection Algorithm                       │
│                                                                     │
│  For candidate runs of printable bytes (≥ min_length, default 4):  │
│                                                                     │
│  1. Printable ranges:                                              │
│     ├── $20–$7E → standard 7-bit ASCII                            │
│     └── $A0–$FE → high-bit ASCII (Apple text)                    │
│                                                                     │
│  2. Classify shape:                                               │
│     ├── First byte = length, body printable → STRING_PASCAL      │
│     ├── Terminated by $00                    → STRING_C           │
│     ├── All high-bit set                     → STRING_HIGH        │
│     └── Otherwise                            → STRING_ASCII       │
│                                                                     │
└────────────────────────────────────────────────────────────────────┘
```

### Fill detection

`FillDetector` marks runs of a single repeated byte (default minimum length 8) as
`FILL`. It is byte-agnostic — any value qualifies — though the common cases are
`$00` (zero fill), `$FF` (erased EPROM), and `$EA` (NOP sled).

```
┌────────────────────────────────────────────────────────────────────┐
│                    Fill Detection Algorithm                         │
│                                                                     │
│  1. Scan for runs of one identical byte.                          │
│  2. Run length ≥ min_length (default 8) → emit a FILL region.     │
│     ├── $00 → zero fill / erased                                  │
│     ├── $FF → unprogrammed EPROM                                 │
│     └── $EA → NOP sled                                            │
│                                                                     │
└────────────────────────────────────────────────────────────────────┘
```

## Using region classification

### In the disassembly view

- **CODE regions** are disassembled as 65816 instructions with automatic,
  colour-coded comments:
  - I/O register names for `$C000`–`$C0FF` accesses.
  - Toolbox-call decoding for `LDX #… / JSL $E10000` patterns.
  - GS/OS and ProDOS 16 call identification.
  - Processor-mode descriptions for `REP`/`SEP`.
  - Common-idiom annotations and branch-direction context (loop vs. skip).
- **DATA regions** are shown as `DC.B`, `DC.W`, `DC.L` directives.
- **STRING regions** are shown as `DC.B "text"` with proper escaping.
- **POINTER regions** are shown as `DC.L $address` with a label when known.
- **UNKNOWN regions** are shown as raw hex bytes.

Auto-comments never override user or listing-file comments.

### In the hex view

- Bytes are colour-coded by region type.
- The tooltip shows region type, source, and label.
- Clicking selects the entire region.

### Manually marking regions

1. Select an address range in the disassembly or hex view.
2. Right-click → **Mark as…**.
3. Choose a region type.
4. The region is stored with `USER_OVERRIDE` priority and persisted to
   `~/.romiigs/region_maps/{md5}.json`, keyed by the ROM's MD5 checksum prefix,
   so it survives between sessions.

## Persistence and serialization

`RegionMap.to_dict()` serializes the map to JSON:

```json
{
  "rom_size": 131072,
  "regions": [
    {
      "start": 16515072,
      "end": 16519168,
      "type": "CODE",
      "source": "JSON_DEFINITION",
      "label": "ToolLocator",
      "metadata": {}
    }
  ]
}
```

Addresses are integers and `type`/`source` are enum names. The persisted store
(`region_storage.py`) wraps this under a `region_map` key alongside
`rom_checksum`, `rom_name`, `rom_size`, and `created`/`modified` timestamps.

## Performance considerations

- **Bounded code trace**: recursive descent is capped at `max_instructions`
  (default 500,000) so a mis-seeded entry point cannot run away.
- **Sorted map**: `RegionMap` keeps regions start-sorted and uses binary search
  (`bisect`) for point and range lookups, so the UI can query the region under
  the cursor cheaply.
- **Adjacent merge**: `merge_adjacent()` coalesces same-type/source regions to
  keep the map compact.

## See also

- [Plugin Developer Guide](PLUGIN_DEVELOPER_GUIDE.md) — the (reserved) custom-detector API.
- [AI Setup Guide](AI_SETUP_GUIDE.md) — the opt-in Ollama annotation assist.
- [Data Structures](DATA_STRUCTURES.md) — the IIgs ROM firmware structures that `STRUCTURE`/`HEADER` regions describe.
- [Troubleshooting](TROUBLESHOOTING.md) — common region-detection issues.
