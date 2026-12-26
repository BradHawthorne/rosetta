# Apple II Software Archaeology Index

This archive contains reverse-engineered analyses of Apple II software titles,
produced by the Rosetta v2 archaeology pipeline. Each title directory contains
extracted files, disassemblies, detokenized BASIC listings, graphics assets,
and a comprehensive README documenting the software's architecture.

See [METHODOLOGY.md](METHODOLOGY.md) for the documentation standards and
directory structure conventions used throughout this archive.

---

## Games

### Action

| Title | Publisher | Year | Platform | Status | Source Recovery | Key Findings |
|-------|-----------|------|----------|--------|----------------|-------------|
| ABM | Muse Software | 1980 | Apple II | Complete | **Iteration 6** | Shape table XOR drawing, combined PRNG/sound engine, self-modifying controller I/O, save/restore pointer system via self-modifying code |
| Genetic Drift | Broderbund | 1981 | Apple II | Complete | **Done** ([GitHub](https://github.com/BradHawthorne/apple_ii_genetic_drift_disassembly)) | Self-relocating binary, pre-shifted sprites, evolution mechanic, Broderbund copy protection, 12-level difficulty system, satellite orbit mechanics |

### Adventure

| Title | Publisher | Year | Platform | Status | Source Recovery | Key Findings |
|-------|-----------|------|----------|--------|----------------|-------------|
| Mystery House | On-Line Systems | 1980 | Apple II | Complete | **Iteration 6** | First graphic adventure, data-driven engine (AGI ancestor), vector line graphics, 25-opcode bytecode interpreter, 42-room map fully decoded |

### Pending

| Title | Publisher | Year | Status |
|-------|-----------|------|--------|
| Aliens | Activision | 1987 | Extracted + music analyzed |

---

## Statistics

| Metric | Count |
|--------|-------|
| Titles analyzed | 3 complete, 1 scaffold |
| Source recoveries | 1 complete (Genetic Drift), 2 in progress (ABM iteration 6, Mystery House iteration 6) |
| Total disassembly lines | ~35,000 |
| Graphics extracted | 139 (97 vectors + 32 sprites + 10 shapes) |
| BASIC programs detokenized | 7 |
| Custom tools written | 7 (render_vectors, extract_sprites, extract_shapes, extract_sound, annotate_genetic_drift_final, annotate_abm_final, annotate_mystery_house_final) |
| Sound files extracted | 1 (Aliens ALIENS.MUS → 29.6s WAV) |
| Deep analysis documents | 3 (engine_analysis.md, deep_binary_analysis.md, game_mechanics.md) |
| Total analysis lines | ~2,000 (793 + 588 + ~600) |

## Archive Source

Disk images sourced from the Asimov Apple II archive mirror at
`a local mirror of the asimov Apple II image archive`.
All titles verified by SHA-256 hash (recorded in each title's README).

## Toolchain

- **cp2** (CiderPress II): Disk image cataloging and file extraction
- **deasmiigs** (Rosetta v2): 6502/65816 disassembly with flow analysis
- **detokenize_basic.py** (Rosetta v2): Applesoft/Integer BASIC detokenization
- **archaeology.py** (Rosetta v2): Pipeline orchestrator
- **extract_sound.py** (Rosetta v2): Apple II sound data extraction and WAV conversion
- **annotate_*_final.py** (per-title): Source recovery transformation scripts (see [METHODOLOGY.md](METHODOLOGY.md) Section 13)

## Deep Analysis Documents

### Mystery House: Engine Analysis
`games/adventure/Mystery House (On-Line Systems 1980)/analysis/engine_analysis.md`

Complete reverse-engineering of the Hi-Res Adventure engine:
- **Room Table:** 42 rooms fully parsed (10 bytes each: room/pic/msg/exits/base_pic)
- **Bytecode Interpreter:** 25 action opcodes decoded with dispatch table at $6535
- **Save Game System:** BSAVE/BLOAD of 2,255 bytes; $FE = carried, $FD = hidden
- **Main Loop:** GameInit -> DisplayRoom -> CommandParser -> ActionExecutor -> loop
- **Memory Layout:** 10KB engine code ($5400-$7B00) + 20KB game data ($0800-$53FF)

### ABM: Deep Binary Analysis
`games/action/ABM (Muse 1980)/analysis/deep_binary_analysis.md`

Three-part investigation of the ABM binary:
- **Shape Table Pointer:** Found at $1D46/$1D49 via absolute-addressed STX/STY. Uses
  self-modifying code save/restore mechanism (not zero-page addressing, which is why
  initial searches missed it)
- **Wave Progression:** Trajectory lookup table at $1643 (~500 bytes), city positions
  at $1850 (arithmetic sequence, step 7), city alive flags at $184A ($FF/80/00)
- **Complete ROM Call Catalog:** 80+ calls to 20 distinct Applesoft/Monitor routines

### Genetic Drift: Game Mechanics
`games/action/Genetic Drift (Broderbund 1981)/analysis/game_mechanics.md`

Complete game mechanics documentation:
- **Satellite System:** Spawns at levels 3-5, 4 per spawn, 256-byte sine orbit tables
- **Difficulty Curve:** 12 levels, 8 lookup tables, 328 hits to max difficulty
- **Level Progression:** 5 levels, 16 aliens per level, $3A counts down from 5
- **Cheat Code:** Shift-N gives +3 lives AND resets difficulty to easiest

## Cross-Title Patterns

Technical patterns observed across multiple titles:

### Screen-Based Collision Detection
Used by: ABM, Genetic Drift

Both games detect collisions by reading pixels from HGR memory (`LDA ($26),Y`)
and testing for non-zero values. This avoids bounding box math entirely -- if
a pixel is already drawn at the target location, it's a hit. Simple, zero extra
memory, but means collision shapes are exactly what's visible on screen.

### Self-Modifying Code for I/O
Used by: ABM (CONTROLS + shape table pointer), Genetic Drift (RWTS)

Both titles write runtime parameters directly into instruction operands. ABM's
ADJUST program POKEs paddle numbers into `LDX #n` instructions. ABM's shape
table save/restore system writes saved pointer values into LDX/LDY operands.
Genetic Drift's bootstrap patches RWTS parameters. This was the standard 6502
technique for parameterized routines -- faster and smaller than pointer indirection.

### HGR Page 1 as Data Storage
Used by: ABM (shape tables in $2000-$3FFF)

Loading a binary that overlaps HGR page 1 memory lets a single BLOAD populate
both code and graphics data. The game then renders on HGR page 2, keeping the
page 1 data intact. Common trick in memory-constrained Apple II titles.

### Inline Parameter Passing
Used by: ABM ($154C), Mystery House (various)

Subroutines extract parameters from the bytes immediately following the JSR
instruction. The subroutine pulls the return address from the stack, reads
the embedded parameter, adjusts the return address to skip it, then returns.
Saves 2 bytes per call site versus `LDA #imm / JSR`.

### Data-Driven Architecture
Used by: Mystery House (condition/action tables)

Mystery House separates game logic from engine code using interpreted data
tables. Rooms, objects, verbs, and game rules are defined as data, not code.
The 25-opcode bytecode interpreter at $6500 dispatches actions via a jump table
at $6535. This pattern evolved directly into Sierra's AGI engine for King's
Quest (1984).

### Difficulty Progression via Lookup Tables
Used by: ABM (trajectory table at $1643), Genetic Drift (8 tables at $576C-$57CB)

Both games store difficulty parameters in pre-computed tables indexed by wave/level
number, rather than computing them algorithmically. This gives designers fine-grained
control over the difficulty curve at every stage, and costs zero runtime CPU.

### Speaker-Toggle Music as Data Tables
Used by: Aliens (ALIENS.MUS at $4100)

Music stored as (note_value, duration) byte pairs, separate from the playback code.
Note values are timer reload counts for the Apple II speaker toggle loop -- higher
values produce lower frequencies. This data-driven approach lets game designers edit
music without modifying code, and multiple tunes can share one playback routine.

## Source Recovery Status

The gold standard for every title is **recovered source code** — clean annotated
assembly with named variables, function-level HOW/WHY comments, and zero machine
noise. See [METHODOLOGY.md Section 13](METHODOLOGY.md) for the full process.

| Title | Status | Variables | Functions | Data Tables | Iterations | Published |
|-------|--------|-----------|-----------|-------------|------------|-----------|
| Genetic Drift | **Complete** | 59 | 67 | 28 | 8 | [GitHub](https://github.com/BradHawthorne/apple_ii_genetic_drift_disassembly) |
| ABM | **Iteration 6** | 32 | 21/21 | 8/8 | 6 | — |
| Mystery House | **Iteration 6** | 30 | 39/39 | 11/11 | 6 | — |
| Aliens | Scaffold only | — | — | — | — | — |
