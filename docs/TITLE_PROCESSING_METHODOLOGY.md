# Title Processing Methodology

## The 7-Phase Archaeology Pipeline

This document formalizes the complete pipeline for processing an Apple II software
title from disk image to publication-ready documentation. It is the reference
methodology for third-party title archaeology in the Rosetta toolchain
(Project Rosetta, version 3.0.0). The worked examples below use ABM (Muse, 1980)
and Genetic Drift (Broderbund, 1981) as illustrative case studies; they are
teaching walkthroughs, not committed repository artifacts.

The archaeology helper scripts live under `scripts/` (for example
`scripts/init_title.py`, `scripts/analyze_binary.py`, `scripts/generate_report.py`);
the compiled toolchain binaries are produced by the CMake/Ninja build under
`build/apps/<tool>/<tool>.exe`.

Each phase transforms the title into a progressively deeper representation:
disk image becomes binary, binary becomes assembly, assembly becomes structured
analysis, and structured analysis becomes annotated, publication-quality
documentation with extracted assets, diagrams, and specialized tools.

The pipeline is partially automated (Phases 1-3, 5) and partially manual
(Phases 4, 6, 7). Automation handles the mechanical work; human expertise handles
interpretation, naming, and narrative.

---

## Pipeline Overview

```
Phase 1: EXTRACTION        Disk image -> raw binaries + BASIC listings
Phase 2: DISASSEMBLY        Binary files -> annotated assembly (via CIDAR)
Phase 3: STRUCTURAL ANALYSIS  Assembly -> comprehensive JSON analysis
Phase 4: ASSET EXTRACTION     Binary -> graphics PNGs, sound analysis, memory maps
Phase 5: REPORT GENERATION    JSON -> human-readable documentation artifacts
Phase 6: ANNOTATION          Iterative source refinement (manual)
Phase 7: VERIFICATION        Round-trip validation + completeness audit
```

### Directory Structure Template

Every title follows this directory layout. The `scripts/init_title.py`
scaffolder creates it; subsequent phases fill it in. Titles are grouped under
`archaeology/games/<category>/<Title> (<Publisher> <Year>)/`.

```
archaeology/
└── Category/Title (Publisher Year)/
    ├── README.md                  Master document (Phase 6)
    ├── notes.md                   Personal observations (ongoing)
    ├── disk_catalog.txt           Phase 1 output: cp2 catalog
    ├── title_source.s             Phase 6 output: recovered source (gold standard)
    │
    ├── extracted/                 Phase 1 output: raw files from disk
    │   ├── FILENAME#TTAAAA        Files with NAPS suffixes (type + aux)
    │   ├── FILENAME#TTAAAA.dproj  deasmiigs project files (Phase 2)
    │   └── ...
    │
    ├── basic/                    Phase 1 output: detokenized BASIC
    │   ├── HELLO.bas              One .bas per Applesoft/Integer BASIC program
    │   └── ...
    │
    ├── disassembly/              Phase 2 output: assembly source
    │   ├── TITLE.s                Clean deasmiigs output per binary
    │   └── ...
    │
    ├── analysis/                 Phase 3/5 output: structured analysis
    │   ├── TITLE_analysis.json    Phase 3: comprehensive JSON (15 sections)
    │   ├── TITLE_symbols.json     Phase 2: extracted symbols
    │   ├── TITLE_xref.html        Phase 2: cross-reference report
    │   ├── memory_map.txt         Phase 5: annotated memory map
    │   ├── function_index.md      Phase 5: function catalog
    │   ├── call_graph.dot         Phase 5: GraphViz call graph
    │   ├── data_catalog.md        Phase 5: data structure catalog
    │   ├── completeness.md        Phase 5: quality assessment
    │   └── sound_analysis.md      Phase 4: sound pattern documentation
    │
    ├── graphics/                 Phase 4 output: extracted visual assets
    │   ├── MANIFEST.md            Required: asset catalog
    │   ├── shape_000.png          Extracted sprites/shapes/screens
    │   └── ...
    │
    └── tools/                    Phases 4/6: title-specific scripts
        ├── README.md              Required: documents all tools
        ├── annotate_TITLE.py      Source recovery transformation script
        ├── extract_shapes.py      Title-specific graphics extractor
        └── ...
```

---

## Phase 1: EXTRACTION (Disk -> Binary)

### Purpose

Extract all files from the disk image into raw binaries and human-readable
listings. This phase establishes the complete file inventory and boot sequence.

### Tools

| Tool | Purpose | Input | Output |
|------|---------|-------|--------|
| `cp2` (CiderPress II) | Disk image extraction (ProDOS / DOS 3.3 / WOZ) | `.dsk`, `.po`, `.woz`, `.2mg` | `extracted/*` with NAPS suffixes |
| `diskiigs` | Native Rosetta disk-image tool (`list`, `extract-all`, `woz-extract`, `rwts-extract`) | `.dsk`, `.po`, `.do`, `.2mg`, `.woz`, `.nib`, `.hdv` | `extracted/*` |
| `scripts/init_title.py` | Scaffolder + Phase 1 driver: runs `cp2 catalog` + `cp2 extract` | Disk image | Full directory scaffold + `disk_catalog.txt` |

> **BASIC detokenization gap.** `scripts/init_title.py --disk-image` attempts to
> detokenize Applesoft/Integer BASIC programs into `basic/*.bas`, but the
> standalone detokenizer that earlier lived under `misc/genetic_drift_fork/` has
> been removed and a re-authored replacement is not yet in-tree; the step
> currently emits a warning and no-ops. Read the raw BASIC bytes (or a
> CiderPress II text export) manually until the detokenizer is restored. This is
> a known, tracked gap — treat it as *planned*, not *proven*.

### Process

#### Step 1: Catalog the disk

```bash
# Using cp2 (preferred -- handles ProDOS, DOS 3.3, and WOZ)
cp2 catalog "ABM.dsk" > disk_catalog.txt

# Native Rosetta alternative for a directory listing
diskiigs list "ABM.dsk" > disk_catalog.txt
```

#### Step 2: Extract all files

```bash
# cp2 extracts with NAPS (Name, Auxtype, Prodos type, Suffix) metadata
cp2 extract "ABM.dsk" --output extracted/

# Automated scaffold + Phase 1 (creates the title tree, runs cp2 catalog + extract)
python scripts/init_title.py "ABM" "Muse Software" 1980 \
       --category action --platform "Apple II" --disk-image "ABM.dsk"
```

#### Step 3: Detokenize BASIC programs

When a disk image is passed, `scripts/init_title.py --disk-image` finds the
Applesoft/Integer BASIC files and attempts to detokenize them into `basic/*.bas`.

> As noted above, the standalone detokenizer is not currently in-tree, so this
> step no-ops with a warning. Until a re-authored detokenizer lands, produce
> `basic/HELLO.bas` manually -- CiderPress II can convert a tokenized Applesoft
> file to a text listing on extraction, or list the program from a WOZ-aware
> emulator -- and save the result under `basic/`.

#### Step 4: Record provenance

Compute the disk image hash and record it in `README.md`:

```bash
sha256sum "ABM.dsk"
```

### Outputs

| Artifact | Location | Description |
|----------|----------|-------------|
| `disk_catalog.txt` | Title root | Raw cp2 catalog output |
| `extracted/*` | `extracted/` | Raw files with NAPS suffixes |
| `basic/*.bas` | `basic/` | Detokenized BASIC listings |

### Example: ABM (Muse 1980)

```bash
# Catalog shows DOS 3.3 format with 8 files
cp2 catalog "ABM.dsk"
# Output:
#  A   $0801  [No Date]     394    768 *HELLO
#  B   $080F  [No Date]   16384  16896 *ABM
#  A   $0801  [No Date]     238    512 *ADJUST
#  B   $0300  [No Date]     256    512 *CONTROLS
#  B   $0300  [No Date]     256    512 *CONTROLS2
#  B   $0300  [No Date]     256    512 *CONTROLS3
#  B   $0300  [No Date]     256    512 *BKUP.CONTROLS

cp2 extract "ABM.dsk" --output extracted/

# The tokenized BASIC programs land in extracted/ (HELLO, ADJUST).
# Detokenize them into basic/*.bas manually until the detokenizer is restored
# (CiderPress II text conversion, or an emulator LIST) -- see the gap note above.
```

### Tips for Phase 1

- **NAPS suffixes decode as:** `#TTAAAA` where `TT` = ProDOS file type, `AAAA` =
  aux type (load address for binaries). Example: `ABM#06080f` is BIN ($06) loaded
  at $080F.
- **DOS 3.3 type codes:** A=Applesoft, B=Binary, I=Integer BASIC, T=Text.
- **WOZ format:** Both CiderPress II and the Rosetta `diskiigs` tool read WOZ
  disk images. `diskiigs woz-info <file.woz>` reports track geometry;
  `diskiigs protect-scan <file.woz> --json` surveys copy protection;
  `diskiigs rwts-extract <file.woz> <out_dir> --best-effort` recovers files from
  flux/protected images; and `diskiigs preserve-copy <input> <output.woz>`
  makes a preservation copy. (WOZ decoding lives in the `diskiigs` tool layer,
  not yet in the reusable `libdisk` library API.)
- **Always check the BASIC listings first.** They reveal the boot sequence, load
  addresses, entry points, and soft switch configuration -- all essential context
  for Phase 2.

---

## Phase 2: DISASSEMBLY (Binary -> Assembly via CIDAR)

### Purpose

Transform raw binary files into annotated assembly source using the deasmiigs
decompiler with its CIDAR (CFG-based Intelligent Disassembly with Automated
Recognition) analysis pipeline. This phase produces the foundation for all
subsequent analysis.

### Tool

**deasmiigs** -- the Rosetta decompiler/disassembler.

Key flags for Apple II title processing:

| Flag | Purpose | Typical Value |
|------|---------|---------------|
| `--cpu 6502` | Target CPU (restricts instruction set) | `6502` for Apple II, `65C02` for IIc/IIe enhanced |
| `--format binary` | Input is a raw binary, not OMF | Always for Apple II extracts |
| `--load ADDR` | Memory address where binary loads | From NAPS suffix or BASIC listing |
| `--entry ADDR` | Execution entry point | Usually same as load address |
| `--apple2-rom` | Inject Apple II ROM symbols (195-entry table) | Always for Apple II titles |
| `--equates` | Emit EQU block and substitute names | Recommended for clean output |
| `--clean` | Suppress analysis noise | Recommended for annotation base |
| `--export-symbols FILE` | Export symbols to JSON | For cross-reference |
| `--export-analysis FILE` | Export full analysis to JSON | Essential for Phase 3 |
| `--xref-html FILE` | Export HTML cross-reference | Browsable report |
| `--quality-report` | Show source recovery metrics | Quality assessment |

### Process

#### Step 1: Determine load address and entry point

Read the BASIC boot loader (from Phase 1) to find BLOAD/CALL commands:

```basic
; From HELLO.bas:
50  POKE -16297,0: POKE -16302,0: POKE -16304,0
60  PRINT CHR$(4);"BLOAD ABM,A$080F"
70  CALL 2063
```

This tells us: load address = $080F, entry point = $080F (2063 = $080F).

#### Step 2: Disassemble with CIDAR pipeline

```bash
# Main binary disassembly
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --equates --clean \
          extracted/ABM#06080f -o disassembly/ABM.s

# With full analysis export
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --equates --clean \
          --export-analysis analysis/ABM_analysis.json \
          --export-symbols analysis/ABM_symbols.json \
          --xref-html analysis/ABM_xref.html \
          --quality-report \
          extracted/ABM#06080f -o disassembly/ABM.s
```

#### Step 3: Disassemble secondary binaries

Many titles have multiple binary files (I/O routines, overlays, data files):

```bash
# CONTROLS binary (loaded at $0300)
deasmiigs --cpu 6502 --format binary --load 0x0300 --entry 0x0300 \
          --apple2-rom --equates --clean \
          extracted/CONTROLS#060300 -o disassembly/CONTROLS.s
```

### CIDAR Analysis Pipeline

The deasmiigs CIDAR pipeline performs these automated analyses:

| Analysis | What It Produces |
|----------|-----------------|
| **Control Flow Graph** | Basic blocks, edges, reachability |
| **Function Detection** | Boundaries, signatures, register usage |
| **Loop Detection** | Type (while/counted/infinite), nesting depth, iteration variables |
| **Pattern Recognition** | 28 code-idiom pattern types (toolbox/GS-OS/ProDOS calls, prologue/epilogue, stack frame, dispatch table, self-modify, soft switch, etc.) |
| **Stack Analysis** | Frame sizes, locals count, balance checking |
| **Data Detection** | Tables, strings, pointers separated from code |
| **Hardware Context** | Subsystem detection (keyboard, video, joystick, speaker, disk) |
| **Cross-References** | Call graph edges, data references, branch targets |
| **Optimization Hints** | Peephole, redundant loads, strength reduction opportunities |

### Outputs

| Artifact | Location | Description |
|----------|----------|-------------|
| `TITLE.s` | `disassembly/` | Clean assembly source |
| `TITLE.dproj` | `extracted/` | deasmiigs project file (re-run metadata) |
| `TITLE_analysis.json` | `analysis/` | Full 15-section JSON (Phase 3 input) |
| `TITLE_symbols.json` | `analysis/` | Machine-readable symbol table |
| `TITLE_xref.html` | `analysis/` | Browsable cross-reference report |

### Tips for Phase 2

- **Self-relocating binaries:** Split at relocation boundaries before disassembly.
  Disassemble each segment at its runtime address. The Genetic Drift bootstrap
  copies $3800-$3FFF down to $0000-$07FF before executing from $4000:

  ```bash
  # Split script extracts segments
  python tools/split_binary.py genetic_drift_game_binary.bin

  # Disassemble each at runtime address
  deasmiigs --cpu 6502 --format binary --load 0x37D7 --entry 0x37D7 \
            --apple2-rom gd_bootstrap.bin -o gd_bootstrap.s
  deasmiigs --cpu 6502 --format binary --load 0x0000 --entry 0x0000 \
            --apple2-rom gd_relocated.bin -o gd_relocated.s
  deasmiigs --cpu 6502 --format binary --load 0x4000 --entry 0x4000 \
            --apple2-rom gd_main.bin -o gd_main.s
  ```

- **Multiple entry points:** Some binaries have multiple entry paths (e.g., a
  reset vector and a warm-start vector). Use `--entry` for the primary and note
  secondary entry points in `notes.md` for manual investigation.

- **Data-heavy binaries:** Binaries with large data regions (sprite tables, level
  maps) will produce better results with `--6502-strict`, which treats
  CPU-incompatible opcodes as data bytes rather than disassembling them as
  65816 instructions.

- **Verbosity levels:** `--raw` selects verbosity 0 (minimal output for automated
  processing); `--annotated` (equivalently `--verbose`) selects verbosity 3 (deep
  analysis). The intermediate levels are reachable via `--verbosity N` (N = 0-3).
  `--clean` is a separate flag that suppresses analysis noise and is the
  recommended base for annotation work; it can be combined with a verbosity level.

---

## Phase 3: STRUCTURAL ANALYSIS (Assembly -> JSON)

### Purpose

Export the complete analysis computed by the CIDAR pipeline as a structured JSON
file. This machine-readable format enables downstream Python tools to generate
reports, call graphs, memory maps, and completeness assessments without re-parsing
the assembly source.

### Tool

**deasmiigs** with `--export-analysis FILE`

This flag serializes all computed analysis data from the `disasm_context_t` into
a single JSON file. It is read-only against the analysis context -- it does not
modify analysis state.

### JSON Structure (15 Sections)

The exported JSON contains these top-level sections:

| Section | Contents | Key Fields |
|---------|----------|------------|
| `meta` | Schema version, generator, input file, size, base address, CPU, format, timestamp | `version` (schema, `"1.0"`), `generator`, `generator_version`, `input_file`, `binary_size`, `base_address`, `cpu_target`, `format`, `timestamp` |
| `quality` | Star rating, code/data byte counts, naming percentages | `stars`, `code_bytes`, `data_bytes`, `named_pct` |
| `memory_map` | Classified regions (code, data, string, unknown) | `start`, `end`, `type`, `name` |
| `functions` | Function catalog with signatures and register usage | `address`, `name`, `size`, `calls`, `regs_used` |
| `call_graph` | Call edges with JSR/JSL type and target | `from`, `to`, `type`, `count` |
| `loops` | Loop analysis with type, nesting, iteration estimates | `address`, `type`, `depth`, `iter_var` |
| `patterns` | Pattern recognition results (28 idiom types) | `address`, `pattern`, `confidence` |
| `variables` | Inferred DP / stack / zero-page variables, per function | `function`, `location`, `offset`, `size`, `name` |
| `strings` | Detected strings with content and encoding | `address`, `content`, `encoding`, `length` |
| `data_structures` | Jump tables, pointer tables, lookup arrays | `address`, `type`, `size`, `entries` |
| `equates` | Used equate definitions (ROM calls, soft switches) | `name`, `value`, `source` |
| `hardware` | I/O access summary by subsystem | `subsystem`, `addresses`, `access_type` |
| `call_sites` | Inline params, toolbox/ProDOS/GS-OS calls | `address`, `target`, `params` |
| `recovery` | Recovery mechanics: coverage, heuristic targets, inline / synthetic entries | `visited_pct`, `code_pct`, `heuristic_targets`, `synthetic_entries`, `inline_sites` |
| `cross_references` | Reference summary and individual entries | `from`, `to`, `type` (call/data/branch) |

### Process

```bash
# Generate the analysis JSON alongside disassembly
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --equates --clean \
          --export-analysis analysis/ABM_analysis.json \
          extracted/ABM#06080f -o disassembly/ABM.s
```

### Example JSON Fragment

```json
{
  "meta": {
    "version": "1.0",
    "generator": "DeAsmIIgs",
    "generator_version": "2.1.4",
    "timestamp": "2026-07-13T14:30:00",
    "input_file": "ABM#06080f",
    "binary_size": 16384,
    "base_address": "0x080F",
    "cpu_target": "6502",
    "format": "binary"
  },
  "quality": {
    "stars": 3,
    "code_bytes": 8192,
    "data_bytes": 6144,
    "unknown_bytes": 2048,
    "total_functions": 47,
    "named_functions": 11,
    "named_pct": 23.4
  },
  "functions": [
    {
      "address": "0x080F",
      "name": "entry_point",
      "size": 42,
      "calls": ["0x0912", "0x0A30"],
      "called_by": [],
      "regs_used": ["A", "X", "Y"],
      "stack_frame": 4
    }
  ],
  "hardware": {
    "keyboard": ["0xC000", "0xC010"],
    "speaker": ["0xC030"],
    "video": ["0xC050", "0xC052", "0xC054", "0xC057"],
    "game_io": ["0xC061", "0xC064"]
  }
}
```

### Tips for Phase 3

- The `meta.version` field (`"1.0"`) is the **analysis-schema** version and
  `meta.generator_version` (`"2.1.4"`) is the exporter's internal revision; both
  are independent of the public toolchain release (Project Rosetta 3.0.0).
- The JSON file can be large (hundreds of KB for complex binaries). The
  `scripts/generate_report.py` tool (Phase 5) consumes it and produces
  human-readable summaries.
- Quality stars (1-5) are computed from code/data ratio, function naming
  percentage, and pattern match density. See the Quality Scoring section below.
- The `memory_map` section is particularly valuable for identifying regions that
  deasmiigs misclassified (data interpreted as code, or vice versa). Use this
  to guide manual corrections in Phase 6.

---

## Phase 4: ASSET EXTRACTION (Graphics, Sound, Data)

### Purpose

Extract and render all non-code assets from the binary: graphics (sprites, shape
tables, screens), sound data (speaker toggle patterns, music tables), and
specialized data (level maps, lookup tables). This phase produces visual and
auditory documentation that complements the code analysis.

### Tools

| Tool | Purpose | Input | Output |
|------|---------|-------|--------|
| `scripts/extract_sprites.py` | HGR sprite extraction with NTSC artifact color | Binary + offsets/tables | `graphics/*.png` |
| `scripts/extract_sound.py` | Speaker ($C030) toggle-timing analysis (frequency/duration estimates) | Analysis JSON + binary | `analysis/sound_analysis.md` |
| `scripts/generate_report.py` | Memory access heatmap (as part of report generation) | Analysis JSON | `analysis/memory_map.html` |
| Title-specific tools | Custom extractors for unusual formats | Binary | `graphics/*.png`, `analysis/*.md` |

### Graphics Extraction

#### Shape Tables (Apple II DRAW/XDRAW format)

Shape tables are used by the Applesoft ROM routines DRAW1 ($F601) and XDRAW1 ($F661).
They consist of directional plotting commands packed 2 per byte.

```bash
# Auto-detect shape tables in the binary
python scripts/extract_sprites.py extracted/ABM#06080f \
       --auto --base 0x080F --ascii

# Manual extraction when you know the table location
# (Shape table header at offset $00F2 from load address)
python scripts/extract_sprites.py extracted/ABM#06080f \
       --offset 0x00F2 --count 10 --scale 4

# Generate sprite sheet (all shapes in one image)
python scripts/extract_sprites.py extracted/ABM#06080f \
       --offset 0x00F2 --count 10 --scale 4 --sheet
```

#### HGR Pre-Shifted Sprites

Many action games use pre-shifted sprite tables for fast blitting. These are
stored as separate copies of each sprite, each shifted right by one pixel.

```bash
# Table-driven extraction: pointer tables + width/height tables
python scripts/extract_sprites.py gd_main.bin \
       --ptr-lo 0x1D7C --ptr-hi 0x1E1D \
       --width-tbl 0x1EBE --height-tbl 0x1F5F \
       --count 20 --base 0x4000 --scale 4
```

#### Full HGR Screens

Title screens and static graphics stored as 8KB HGR dumps:

```bash
# Extract from a known offset (8192 bytes = one full HGR page)
python scripts/extract_sprites.py binary.bin \
       --offset 0x0000 --width 40 --height 192 --count 1
```

### Sound Extraction

Apple II sound is generated by toggling the speaker at address $C030. Pitch is
controlled by the timing loop between toggles; duration by the outer loop count.

`scripts/extract_sound.py` is analysis-driven: it reads the Phase 3 analysis
JSON, locates the functions that touch `$C030` (SPKR) from the `hardware`
section, examines the timing loops around each toggle, and estimates the emitted
frequencies and note durations. It emits a Markdown report (no WAV rendering).

```bash
# Analyze speaker-toggle timing from the analysis JSON + binary
python scripts/extract_sound.py analysis/ABM_analysis.json extracted/ABM#06080f \
       --output analysis/sound_analysis.md
```

### Memory Visualization

The interactive memory heatmap (code / data / string / I-O regions) is emitted
by `scripts/generate_report.py` as `analysis/memory_map.html`, derived from the
`memory_map` section of the Phase 3 analysis JSON. There is no separate
visualization tool; the report generator produces the heatmap alongside the
other artifacts (see Phase 5).

```bash
# memory_map.html is written into the output directory by the report generator
python scripts/generate_report.py analysis/ABM_analysis.json --output analysis/
```

### Graphics Manifest

After extracting graphics, create `graphics/MANIFEST.md`:

```markdown
# Graphics Manifest

## Rendering Details

- **Format:** Apple II shape table (DRAW/XDRAW format)
- **Palette:** Green phosphor monochrome
- **Scale:** 4x from original resolution
- **Tool:** `scripts/extract_sprites.py`

## Assets

| File | Description | Source | Notes |
|------|-------------|--------|-------|
| shape_000.png | City silhouette | Shape table at +$00F2, shape 0 | 88x20, background |
| shape_001.png | Missile | Shape table at +$00F2, shape 1 | 4x8, player projectile |
| shape_002.png | ABM launcher | Shape table at +$00F2, shape 2 | 8x12, player base |
```

### Outputs

| Artifact | Location | Description |
|----------|----------|-------------|
| `*.png` | `graphics/` | Rendered sprites, shapes, screens |
| `MANIFEST.md` | `graphics/` | Asset catalog with descriptions |
| `sound_analysis.md` | `analysis/` | Speaker-toggle timing / frequency documentation |
| `memory_map.html` | `analysis/` | Interactive memory heatmap (from the report generator) |

### Tips for Phase 4

- **Finding sprite tables:** Look for calls to DRAW/XDRAW in the disassembly,
  then trace back to find the shape table pointer. The shape table header
  contains a count and offset table.
- **HGR color:** The `--ascii` mode of `extract_sprites.py` provides quick
  terminal previews without Pillow. Full NTSC artifact color rendering requires
  Pillow.
- **Sound timing:** The frequency formula is
  `freq = CPU_CLOCK / (2 * CYCLES_PER_ITER * note_value)` where CPU_CLOCK =
  1023000 Hz. The CYCLES_PER_ITER depends on the specific playback routine
  (typically 10-30 cycles per iteration).

---

## Phase 5: REPORT GENERATION (JSON -> Documentation)

### Purpose

Transform the machine-readable JSON analysis (Phase 3) into human-readable
documentation artifacts: annotated memory maps, function indexes, call graph
diagrams, data catalogs, and completeness assessments.

### Tool

**scripts/generate_report.py** -- consumes the `--export-analysis` JSON and
produces the full set of documentation files in one pass. It always emits every
artifact (there are no per-report flags); pass `--output` (default `analysis`)
for the destination directory and optionally `--project-dir` to resolve
title-relative paths.

### Process

```bash
# Generate all reports from the analysis JSON into analysis/
python scripts/generate_report.py analysis/ABM_analysis.json --output analysis/

# Resolve title-relative paths against the title directory
python scripts/generate_report.py analysis/ABM_analysis.json \
       --output analysis/ --project-dir .
```

Each run writes `memory_map.txt`, `memory_map.html`, `function_index.md`,
`call_graph.dot`, `data_catalog.md`, and `completeness.md`.

### Output Artifacts

#### memory_map.txt

Annotated memory map derived from the JSON `memory_map` section:

```
Address Range     Size    Type    Description
─────────────────────────────────────────────────────────────
$0000-$00FF       256     ZP      Zero page (game variables)
$0300-$035F        96     Code    CONTROLS -- I/O jump table
$080F-$1FFF      6129     Code    Game engine
$2000-$3FFF      8192     Data    Shape table (overlaps HGR page 1)
$4000-$5FFF      8192     HGR     HGR Page 2 (active display)
```

#### function_index.md

Sorted catalog of all detected functions with addresses, sizes, and purposes:

```markdown
# Function Index

| Address | Name | Size | Calls | Called By | Purpose |
|---------|------|------|-------|-----------|---------|
| $080F | entry_point | 42 | 3 | -- | Main entry, initializes game |
| $0839 | init_graphics | 28 | 1 | entry_point | Set up HGR mode |
| $0855 | main_loop | 156 | 12 | entry_point | Game loop |
```

#### call_graph.dot

GraphViz DOT format call graph for visualization:

```dot
digraph call_graph {
    rankdir=LR;
    node [shape=box, style=filled, fillcolor=lightyellow];
    "entry_point" -> "init_graphics";
    "entry_point" -> "main_loop";
    "main_loop" -> "read_input";
    "main_loop" -> "update_state";
    "main_loop" -> "draw_frame";
}
```

Render with: `dot -Tsvg analysis/call_graph.dot -o analysis/call_graph.svg`

#### data_catalog.md

Catalog of all detected data structures:

```markdown
# Data Structure Catalog

## Jump Tables
| Address | Entries | Target Range | Purpose |
|---------|---------|-------------|---------|
| $1A00 | 12 | $0900-$0FFF | State machine dispatch |

## Lookup Tables
| Address | Size | Entry Size | Purpose |
|---------|------|-----------|---------|
| $576C | 12 | 1 byte | Difficulty: frame speed |
| $5778 | 12 | 1 byte | Difficulty: spawn rate |

## Strings
| Address | Length | Content |
|---------|--------|---------|
| $4E00 | 14 | "PRESS ANY KEY" |
| $4E10 | 11 | "GAME  OVER" |
```

#### completeness.md

Quality assessment with coverage metrics:

```markdown
# Completeness Assessment

## Quality Score: 3/5 stars

| Metric | Value | Target | Status |
|--------|-------|--------|--------|
| Functions detected | 47 | -- | -- |
| Functions named | 11 | 80%+ | 23% (needs work) |
| Code bytes classified | 8192 | 90%+ | 50% |
| Data regions identified | 6144 | 80%+ | 37% |
| Strings extracted | 8 | all | partial |
| ROM calls annotated | 14/14 | 100% | complete |
| Hardware I/O documented | 6/6 | 100% | complete |

## Gaps
- 36 unnamed functions need semantic labels
- $2000-$3FFF region needs data type classification
- No sound analysis performed yet
```

### Tips for Phase 5

- Run report generation after Phase 3 completes. Re-run after Phase 6 iterations
  to track quality improvements.
- The call graph DOT file can be rendered to SVG, PNG, or PDF using GraphViz.
  Install GraphViz separately (`apt install graphviz` or `choco install graphviz`).
- The completeness report drives Phase 6 priorities: focus on the largest gaps
  first.

---

## Phase 6: ANNOTATION (Iterative Source Refinement)

### Purpose

Transform raw machine disassembly into recovered source code through iterative
refinement. This is the most labor-intensive phase and produces the highest-value
artifact: clean, annotated assembly that reads as if the original programmer
wrote it.

### Method

Source recovery uses a **Python transformation script** that reads the raw
deasmiigs output and produces clean annotated source. Each iteration focuses on
a specific quality dimension.

### The Transformation Script

Create `tools/annotate_TITLE_final.py` with hardcoded knowledge dictionaries:

```python
#!/usr/bin/env python3
"""annotate_TITLE_final.py -- Source Recovery for TITLE (Publisher, Year)"""

# Zero-page variable names and descriptions
ZERO_PAGE = {
    0x0E: ("gen_ptr_lo", "General pointer low byte"),
    0x10: ("lives",      "Lives remaining (starts at 3)"),
    # ... every known variable
}

# Function-level HOW/WHY annotations
FUNCTIONS = {
    0x080F: ("GameInit",
        "HOW: Clears zero page, sets up HGR mode, loads shape table...",
        "WHY: Initialization must happen before the main loop..."),
    # ... every identified routine
}

# Subroutine call labels
CALL_LABELS = {
    0x0403: "RandomByte",
    0x0416: "DrawSprite",
    # ... every frequently-called routine
}

# Data table annotations
DATA_TABLES = {
    0x576C: "Difficulty Table: Frame Speed (12 entries, indexed by level)",
    # ... every data table
}
```

### Iteration Process

Quality is achieved through numbered iterations, each with a specific focus:

| Iteration | Focus | Typical Changes |
|-----------|-------|-----------------|
| 1 | **Foundation** | Strip deasmiigs noise, inject EQU block, named variables |
| 2 | **Structure** | Add function HOW/WHY block comments, section headers |
| 3 | **Data** | Document data tables, add call labels to JSR instructions |
| 4 | **Coverage** | Expand coverage to remaining unlabeled routines |
| 5 | **Polish** | Fix residual noise, improve comment quality |
| 6 | **Correctness** | Fix data region misinterpretations, era-appropriate terms |
| 7 | **Labels** | Replace auto-generated `loc_`/`sub_` labels with semantic names |
| 8 | **Completeness** | Branch target labels, inline memory address comments |

Each iteration follows this cycle:

```
1. Run quality audit (automated noise checker + manual review)
2. Identify issues (noise patterns, missing labels, wrong comments)
3. Update the knowledge dictionaries in the transformation script
4. Re-run the script
5. Verify with automated checkers (target: 0 noise matches)
6. Commit iteration with quality metrics
```

### Quality Targets

| Metric | Target | How to Measure |
|--------|--------|----------------|
| Machine noise | 0 matches | Regex scan for ~50 deasmiigs patterns |
| Function naming | 80%+ | Named functions / total functions |
| Variable naming | 100% of known | All identified zero-page vars have names |
| Bare JSR/JMP calls | Minimize | Count JSR/JMP without inline comments |
| HOW/WHY coverage | All major routines | Block comment before every significant function |

### Noise Patterns to Strip

The transformation script should remove these deasmiigs annotation artifacts:

- Register liveness tracking: `; A=[$0028] X=$0003 Y=$00`
- Stack depth annotations: `; [stack depth: 4]`
- Optimization hints: `; OPT: redundant load`
- Loop markers: `; LOOP_START`, `; LOOP_END`
- Pattern match tags: `; PATTERN: bcd_add`
- Basic block boundaries: `; --- BB_0x1234 ---`
- Unreachable code markers: `; UNREACHABLE`

### Writing Good Annotations

Every function block comment needs both HOW and WHY:

```asm
; -- DrawMissile -------------------------------------------------------
; HOW: Loads shape index from missile_type, sets ROT=0, SCALE=1,
;      calls XDRAW at the missile's current (X,Y) position. XDRAW
;      uses XOR mode, so calling twice erases the previous image.
; WHY: XOR drawing eliminates the need to save/restore background
;      pixels. On a 1 MHz 6502 with no hardware sprites, this is
;      the fastest way to animate small objects.
```

### Outputs

| Artifact | Location | Description |
|----------|----------|-------------|
| `title_source.s` | Title root | The deliverable: recovered source |
| `annotate_TITLE_final.py` | `tools/` | Transformation script |

---

## Phase 7: VERIFICATION & PUBLICATION

### Purpose

Validate that the recovered source is correct (round-trip byte-identical with
the original binary) and complete (passes the quality checklist). Publish the
results as a standalone artifact.

### Round-Trip Validation

Use `deasmiigs --validate` to verify the disassembly reassembles to the
original binary. Exact byte-match is now the default (`--validate-exact` is
retained only for backward compatibility); pass `--validate-size-only` for the
lenient mode. For batch round-trip checks across many binaries, use
`scripts/roundtrip_test.py`, which drives `deasmiigs` and `asmiigs` end to end.

```bash
# Round-trip validation: disassemble, reassemble, compare
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --validate \
          extracted/ABM#06080f

# Keep intermediate files for debugging
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --validate --validate-keep --validate-exact \
          extracted/ABM#06080f

# JSON output for automated CI checks
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --validate --validate-json \
          extracted/ABM#06080f
```

### Completeness Checklist

See the full checklist in the Appendix below.

### Publication

Completed source recoveries should be published to standalone GitHub repositories.
The repository should contain:

```
repository/
├── README.md                  Comprehensive architecture documentation
├── title_source.s             Recovered source code
├── original_binary.bin        Original binary for verification
├── manual.pdf                 Original instruction manual (if available)
├── disassembly/
│   ├── title_complete.s       Full deasmiigs output (reference)
│   └── title_annotated.s      Intermediate annotated version
├── analysis/
│   ├── title_analysis.json    Structural analysis JSON
│   ├── memory_map.txt         Annotated memory map
│   ├── call_graph.svg         Visual call graph
│   └── ...
├── graphics/
│   ├── MANIFEST.md            Asset catalog
│   ├── sprite_*.png           Extracted assets
│   └── ...
└── tools/
    ├── README.md              Tool documentation
    ├── annotate_title.py      Transformation script
    └── extract_*.py           Asset extraction tools
```

---

## Quality Scoring (1-5 Stars)

Quality is assessed across multiple dimensions and summarized as a star rating:

### Star Definitions

| Stars | Level | Criteria |
|-------|-------|----------|
| 1 | **Raw** | Machine disassembly only. No human annotation. Code/data separation may be incorrect. Auto-generated labels only. |
| 2 | **Cataloged** | Boot sequence traced. File inventory complete. Load addresses verified. BASIC listings decoded. Key entry points identified. |
| 3 | **Analyzed** | Functions detected and partially named (25-50%). Memory map documented. Data tables identified. Hardware I/O mapped. Graphics format identified. |
| 4 | **Annotated** | Functions 50-80% named with HOW/WHY comments. Graphics extracted and cataloged. Sound analyzed. Game mechanics documented. Call graph generated. Data tables fully documented. |
| 5 | **Recovered** | Functions 80%+ named. Zero machine noise. Round-trip validated. All assets extracted. Complete game architecture documented. Enhancement-ready. Publication-quality README. |

### Scoring Formula

The automated quality score from deasmiigs uses these weights:

```
score = (code_ratio * 0.3) + (naming_pct * 0.3) + (pattern_density * 0.2) + (coverage * 0.2)

where:
  code_ratio    = code_bytes / total_bytes         (0.0 - 1.0)
  naming_pct    = named_functions / total_functions (0.0 - 1.0)
  pattern_density = patterns_matched / code_bytes   (normalized 0.0 - 1.0)
  coverage      = classified_bytes / total_bytes    (0.0 - 1.0)

Stars:
  score >= 0.80 -> 5 stars
  score >= 0.60 -> 4 stars
  score >= 0.40 -> 3 stars
  score >= 0.20 -> 2 stars
  score <  0.20 -> 1 star
```

The automated score measures machine analysis quality only. Human annotation
quality (HOW/WHY comments, game mechanics documentation, asset extraction)
must be assessed manually.

---

## Common Issues and Solutions

### Self-Relocating Binaries

**Problem:** The binary copies itself to a different address before executing.
The load address and runtime address are different.

**Solution:** Identify the relocation code (usually at the entry point), split
the binary at segment boundaries, and disassemble each segment at its runtime
address.

**Detection:** Look for block copy patterns in the first few instructions:
```asm
; Typical self-relocation pattern:
    LDA #<source
    STA ptr_lo
    LDA #>source
    STA ptr_hi
    LDY #$00
loop:
    LDA (ptr),Y
    STA dest,Y
    ...
```

### DOS 3.3 vs ProDOS

| Aspect | DOS 3.3 | ProDOS |
|--------|---------|--------|
| Disk format | `.dsk` (140KB, 35 tracks) | `.po` (140KB or 800KB) |
| File type codes | Single letter (A, B, I, T) | Three-letter ($06=BIN, $FC=BAS) |
| Load address | In 4-byte binary header | In aux type field |
| NAPS suffix | `#TTAAAA` with DOS-3.3 mapping | `#TTAAAA` with ProDOS codes |
| Extraction tool | `cp2` or `diskiigs dos33-extract-all` | `cp2` or `diskiigs extract-all` |
| Sector interleave | None in `.dsk` format | Physical-to-logical translation |

**Tip:** cp2 handles both formats transparently. Use `diskiigs`
(`dos33-extract-all` / `dos32-extract-all` / `extract-all`) as the native
alternative, or for damaged and copy-protected images (`rwts-extract`).

### WOZ Format

**Problem:** WOZ disk images contain raw flux data, not decoded sectors. They
preserve copy protection but are harder to extract from.

**Solution:** Use the Rosetta `diskiigs` tool, which decodes WOZ directly:
`diskiigs woz-info` for geometry, `diskiigs protect-scan` for a protection
survey, and `diskiigs rwts-extract ... --best-effort` (or `diskiigs extract-all`)
to recover files. CiderPress II (cp2) is an equally capable alternative. If a
title uses exotic protection that defeats both, use a WOZ-aware emulator to copy
files onto a standard image, then extract from that.

**Note:** WOZ decoding currently lives in the `diskiigs` tool layer rather than
in the reusable `libdisk` library API; promoting it into `libdisk` is a tracked
follow-up.

### Mixed Code/Data Regions

**Problem:** deasmiigs misinterprets data bytes as instructions, producing
nonsensical assembly in data regions.

**Solution:**
1. Check the `memory_map` section of the analysis JSON (Phase 3) for region
   classifications.
2. Use `--6502-strict` to treat CPU-incompatible opcodes as data.
3. In the annotation script (Phase 6), convert misinterpreted regions to HEX
   directives.
4. Add data region markers to guide future disassembly runs.

### Large Data Tables

**Problem:** Sprite tables, level maps, and lookup tables can be thousands of
bytes. Disassembling them as code produces pages of garbage.

**Solution:** Identify table boundaries from pointer references in the code,
then mark those regions as data in the annotation script:

```python
# In annotate_TITLE_final.py
DATA_REGIONS = [
    (0x2000, 0x3FFF, "Shape table data"),
    (0x576C, 0x57A0, "Difficulty lookup tables"),
]
```

### 65816 Artifacts in 6502 Disassembly

**Problem:** Even with `--cpu 6502`, some edge cases may produce 65816
instruction mnemonics in data regions.

**Solution:** Use `--6502-strict` which treats any opcode not in the 6502
instruction set as a data byte. This is particularly important for binaries
with large embedded data.

---

## Appendix A: Completeness Assessment Checklist

This checklist defines the quality standard for a fully processed title. It
answers the fundamental question:

> "Does the resulting output fully explain all aspects of the title with detailed
> documentation, annotation, graphic translation, sound translation, diagrams,
> maps and specialized data and coding tools as needed to manipulate the title?
> If needed, could we now enhance as an expansion title or remake the title with
> feature improvements using the toolchain with the completeness of our output?"

A title is complete when all applicable items are checked:

### Code Documentation

- [ ] All code documented with function names, HOW/WHY annotations
- [ ] Zero machine noise remaining in recovered source
- [ ] Every zero-page variable named and described
- [ ] Every ROM call identified and annotated
- [ ] Every soft switch access documented with context
- [ ] Self-modifying code patterns identified and explained
- [ ] Inline parameter passing documented

### Visual Assets

- [ ] All graphics extracted, rendered, and cataloged in MANIFEST.md
- [ ] Sprite format documented (shape table, pre-shifted, bitmap, vector)
- [ ] Color model documented (monochrome, NTSC artifact, lo-res)
- [ ] Animation sequences identified and frame order documented
- [ ] Title screen captured

### Audio Assets

- [ ] Sound patterns analyzed and documented
- [ ] Speaker toggle timing loops measured and frequencies calculated
- [ ] Music data decoded (if present)
- [ ] Sound effects cataloged with trigger conditions

### Memory Architecture

- [ ] Memory map generated and annotated
- [ ] All address ranges classified (code, data, graphics, I/O)
- [ ] Overlapping regions documented (HGR page conflicts, DOS workspace)
- [ ] Stack usage analyzed
- [ ] Zero page allocation map complete

### Game Mechanics (for games)

- [ ] Game mechanics documented (controls, scoring, difficulty, algorithms)
- [ ] Main loop structure documented with frame timing
- [ ] State machine transitions mapped
- [ ] Difficulty progression system documented
- [ ] Input handling documented (keyboard, joystick, paddle)
- [ ] Collision detection algorithm explained
- [ ] Random number generation method documented
- [ ] Easter eggs and cheat codes discovered and documented

### Data Structures

- [ ] Data structures cataloged (tables, strings, pointers)
- [ ] Jump tables documented with all targets
- [ ] Lookup tables documented with value ranges and purposes
- [ ] String tables extracted with encoding noted (high-bit ASCII, etc.)
- [ ] Pointer tables documented with cross-references

### Analysis Artifacts

- [ ] Call graph generated (DOT/SVG)
- [ ] Cross-reference report generated (HTML)
- [ ] Memory access heatmap generated
- [ ] Analysis JSON exported with all 15 sections

### Verification

- [ ] Build instructions: source reassembles to byte-identical binary
- [ ] Round-trip validation passes (`deasmiigs --validate`)
- [ ] Boot sequence traced and verified against emulator
- [ ] Graphics renders match emulator screenshots
- [ ] All findings verified against actual binary (no guessing)

### Tools and Reproducibility

- [ ] Specialized tools documented in tools/ with README
- [ ] All extraction commands recorded and reproducible
- [ ] Transformation script committed and documented
- [ ] SHA-256 hash of original disk image recorded

### Enhancement Readiness

- [ ] Enhancement readiness assessed
- [ ] Code architecture understood well enough to modify
- [ ] Data format understood well enough to create new content
- [ ] Graphics pipeline understood well enough to add new sprites
- [ ] Sound system understood well enough to add new effects
- [ ] Build pipeline documented: source -> binary -> disk image

---

## Appendix B: Tool Reference

### Core Rosetta Tools

Built by the CMake/Ninja build; the single-config layout is
`build/apps/<tool>/<tool>.exe`.

| Tool | Binary | Purpose |
|------|--------|---------|
| deasmiigs | `build/apps/deasmiigs/deasmiigs.exe` | Source-recovery disassembler with CIDAR analysis |
| asmiigs | `build/apps/asmiigs/asmiigs.exe` | 65816 assembler (ORCA/M-compatible syntax) |
| linkiigs | `build/apps/linkiigs/linkiigs.exe` | OMF linker |

### Python Archaeology Tools

All archaeology helper scripts live under `scripts/`.

| Tool | Location | Purpose |
|------|----------|---------|
| `init_title.py` | `scripts/` | Scaffold a title directory; run `cp2 catalog` + `cp2 extract` (Phase 1) |
| `analyze_binary.py` | `scripts/` | Unified orchestrator: `deasmiigs` → `extract_sprites` → `extract_sound` → `generate_report` (Phases 2-5) |
| `extract_sprites.py` | `scripts/` | HGR sprite extraction and rendering (manual / table-driven / auto-detect) |
| `extract_sound.py` | `scripts/` | Speaker ($C030) toggle-timing analysis from the analysis JSON |
| `generate_report.py` | `scripts/` | Memory map (`.txt`/`.html`), function index, call graph, data catalog, completeness |
| `bootstrap_title_tools.py` | `scripts/` | Seed per-title `tools/postprocess.py` and `tools/deep_dive.py` stubs |
| `run_title_postprocess.py` | `scripts/` | Batch-run per-title postprocess tools across an archaeology tree |
| `archaeology_validate.py` | `scripts/` | Batch validation runner over a disk-image archive |
| `roundtrip_test.py` | `scripts/` | Disassemble → reassemble → byte-compare harness (Phase 7) |

> **Removed helpers.** The earlier `misc/genetic_drift_fork/` extractors
> (`extract_dos33.py`, `extract_prodos.py`, `detokenize_basic.py`, `memviz.py`,
> `disasm6502.py`) are gone. ProDOS / DOS 3.3 extraction is now handled by `cp2`
> and `diskiigs`; the memory heatmap by `generate_report.py`; disassembly by
> `deasmiigs`. A re-authored BASIC detokenizer is the one still-open gap (Phase 1).

### External Tools

| Tool | Purpose | Source |
|------|---------|--------|
| cp2 (CiderPress II) | Disk image extraction | [github.com/fadden/CiderPress2](https://github.com/fadden/CiderPress2) |
| GraphViz | Call graph rendering | [graphviz.org](https://graphviz.org/) |
| Pillow (PIL) | PNG image output | `pip install Pillow` |

---

## Appendix C: Complete Example -- ABM (Muse 1980)

This appendix walks through the full pipeline for ABM, a 1980 Missile Command
clone by Muse Software for the Apple II. The steps are shown individually for
clarity; `scripts/analyze_binary.py` runs Phases 2-5 in one shot:

```bash
python scripts/analyze_binary.py extracted/ABM#06080f \
       --load 0x080F --entry 0x080F --cpu 6502 --apple2-rom \
       --project-dir "archaeology/games/action/ABM (Muse 1980)"
```

### Phase 1: Extraction

```bash
# Catalog the DOS 3.3 disk
cp2 catalog "ABM.dsk" > disk_catalog.txt

# Extract all files (tokenized HELLO / ADJUST land in extracted/)
cp2 extract "ABM.dsk" --output extracted/

# Detokenize HELLO / ADJUST into basic/*.bas manually until the detokenizer
# is restored (standalone detokenizer not yet in-tree -- see Phase 1 gap note)
```

### Phase 2: Disassembly

```bash
# Main game binary (16,384 bytes at $080F)
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --equates --clean \
          --export-analysis analysis/ABM_analysis.json \
          --export-symbols analysis/ABM_symbols.json \
          --xref-html analysis/ABM_xref.html \
          --quality-report \
          extracted/ABM#06080f -o disassembly/ABM.s

# I/O configuration binaries (256 bytes each at $0300)
deasmiigs --cpu 6502 --format binary --load 0x0300 --entry 0x0300 \
          --apple2-rom --equates --clean \
          extracted/CONTROLS#060300 -o disassembly/CONTROLS.s

deasmiigs --cpu 6502 --format binary --load 0x0300 --entry 0x0300 \
          --apple2-rom --equates --clean \
          extracted/CONTROLS2#060300 -o disassembly/CONTROLS2.s

deasmiigs --cpu 6502 --format binary --load 0x0300 --entry 0x0300 \
          --apple2-rom --equates --clean \
          extracted/CONTROLS3#060300 -o disassembly/CONTROLS3.s
```

### Phase 3: Structural Analysis

The `--export-analysis` flag in Phase 2 already generated the JSON. Verify it:

```bash
python -c "import json; d=json.load(open('analysis/ABM_analysis.json')); print(f'Sections: {list(d.keys())}')"
# Expected: ['meta', 'quality', 'memory_map', 'functions', 'call_graph', 'loops',
#            'patterns', 'variables', 'strings', 'data_structures', 'equates',
#            'hardware', 'call_sites', 'recovery', 'cross_references']
```

### Phase 4: Asset Extraction

```bash
# Extract shape table graphics
python scripts/extract_sprites.py extracted/ABM#06080f \
       --offset 0x00F2 --count 10 --scale 4 --ascii

# Sound analysis (speaker-toggle timing from the analysis JSON)
python scripts/extract_sound.py analysis/ABM_analysis.json extracted/ABM#06080f \
       --output analysis/sound_analysis.md

# The memory heatmap (analysis/memory_map.html) is produced in Phase 5 below
```

### Phase 5: Report Generation

```bash
python scripts/generate_report.py analysis/ABM_analysis.json --output analysis/
```

### Phase 6: Annotation

```bash
# Run the title-specific transformation script (lives in the title's tools/ dir)
python tools/annotate_abm_final.py

# Output: archaeology/games/action/ABM (Muse 1980)/abm_source.s
```

### Phase 7: Verification

```bash
# Round-trip validation
deasmiigs --cpu 6502 --format binary --load 0x080F --entry 0x080F \
          --apple2-rom --validate --validate-exact \
          extracted/ABM#06080f

# Run completeness checklist (manual review)
```

---

## Appendix D: Relationship to Other Documentation

This methodology document complements several other documents in the Rosetta
project:

| Document | Purpose | Relationship |
|----------|---------|-------------|
| `docs/ANNOTATION_PHASES.md` | The two-pass annotation model for recovered source | Formalizes the annotation passes summarized in Phase 6 |
| `docs/ANNOTATION_WORKFLOW.md` | Annotation record formats and evidence workflow | Governs how Phase 6 annotations are structured and justified |
| `docs/REASSEMBLY_PIPELINE.md` | Reassembly / round-trip workflow | Companion to the Phase 7 round-trip validation |
| `scripts/init_title.py` (docstring) | Title directory scaffold and layout | Creates the directory structure this pipeline fills in |
| `AGENTS.md` | Project-wide build commands and architecture | References the `deasmiigs` flags used in Phase 2 |

### Scope

- **Title processing** (this document): Takes a third-party Apple II title
  (game, application, utility) from disk image to fully documented, annotated
  source. The subject is software written by external developers.

---

*Document revision: 1.1 (paths, tool signatures, and counts verified against the
live tree).*
*Illustrated with the ABM and Genetic Drift archaeology walkthroughs.*
*Project Rosetta, version 3.0.0.*
