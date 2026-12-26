# romiigs — Apple IIGS ROM Explorer Design

> **Status:** Implemented. `romiigs` ships in the Rosetta toolchain (canonical version
> `3.0.0`) as a cross-platform **PySide6 desktop application** — not the C++ CLI this
> document originally sketched. This file is the architecture rationale; for live
> capability, metrics, and keyboard reference see the application README
> ([`apps/romiigs/README.md`](../../apps/romiigs/README.md)). Measured facts below were
> verified against the tree on 2026-07-14.

## Purpose

`romiigs` is a GUI-first workbench for working with Apple IIGS ROM images. It provides:

- **ROM archaeology** — byte-accurate hex editing plus a live 65816 disassembly view with
  automatic region classification (code / data / strings / tables / pointers / fill /
  structures) and auto-generated comments.
- **Analysis** — cross-reference (call-graph) tracking, an interactive memory map, a
  data-structure inspector, and side-by-side / unified ROM diffing.
- **Editing & rebuild** — region-aware editing, source export to `.asm`, ROM (re)packing,
  and instruction-level round-trip checking (disassembly size/opcode consistency today;
  an `asmiigs`-backed byte-identical re-encode is planned).
- **Patch interchange** — IPS and BPS patch import/export.
- **Toolchain integration** — reassembly through `asmiigs` / `linkiigs` and export of
  symbols/listings back into the Rosetta workflow.

The tool is standalone Python: it does **not** link `lib65816` or any of the C libraries —
it carries its own pure-Python 65816 disassembler (`core/disasm.py`).

## Use Cases

1. **ROM annotation** — explore and annotate historic ROMs (ROM 01, ROM 03) and prototype
   4-bank ROMs, persisting region maps and comments per ROM checksum.
2. **ROM patching** — make targeted edits and rebuild; export the delta as IPS/BPS.
3. **ROM comparison** — diff two revisions to identify and classify changes.
4. **Custom ROM creation** — assemble modified or new ROM images, including **ROM5**
   (Brad's generic public name for any custom ROM built after ROM 04).
5. **Validation** — rebuild a ROM and confirm it re-checksums / re-identifies; instruction
   round-trip checking verifies the disassembler's size/opcode consistency (a full
   `asmiigs`-backed byte-identical re-encode is planned).

## Architecture

`romiigs` is a single Python package (`src/romiigs/`, ~54,000 LOC across 108 modules;
~75,000 Python LOC for the whole app once its test suite is counted) with a
clean core/UI split. The **core** is GUI-agnostic and independently testable; the **ui**
layer (PySide6) and the **cli** layer are two front-ends over the same core; the
**toolchain** layer shells out to the Rosetta C tools.

```
                         ┌───────────────────────────────────────────┐
   entry points          │              front-ends                   │
   (pyproject.scripts)   │                                           │
   romiigs / romiigs-gui ─▶  ui/        PySide6 desktop app          │
   romiigs-cli ──────────▶  cli/        argparse subcommands +       │
   romiigs-slice/…       │              standalone helpers           │
                         └───────────────────┬───────────────────────┘
                                             │  (no Qt dependency below this line)
                         ┌───────────────────▼───────────────────────┐
                         │  core/   — GUI-agnostic engine             │
                         │                                            │
                         │  rom_file / rom_variant / rom_definitions  │  ROM I/O + bank model
                         │  detection_engine + detectors/ (6)         │  region classification
                         │  region_map / region_storage / annotations│  overlay + persistence
                         │  disasm  (native 65816 + auto-comments)    │  disassembly
                         │  hw_registers / toolbox_reference / xref   │  symbol + call resolution
                         │  diff_engine / patch_engine / patch_formats│  compare + IPS/BPS
                         │  roundtrip_validator / rom_packer /        │  rebuild + verify
                         │      firmware_build / source_export        │
                         │  ai_* (Ollama annotation, optional)        │  LLM-assisted comments
                         └───────────────────┬───────────────────────┘
                                             │
                         ┌───────────────────▼───────────────────────┐
                         │  toolchain/  — Rosetta C-tool bridge       │
                         │  build_runner → asmiigs / linkiigs         │
                         └───────────────────────────────────────────┘
```

### Region classification model (the core abstraction)

Every ROM byte is classified into exactly one region type. Classifications come from
several sources, resolved by a fixed **priority ladder** so a human decision always wins
over an automated guess:

```
USER_OVERRIDE  >  LISTING_FILE  >  AI_ANNOTATION  >  JSON_DEFINITION
               >  ANNOTATION    >  PLUGIN         >  AUTO_DETECTED
```

Auto-detection is performed by `core/detection_engine.py` dispatching to six heuristic
detectors under `core/detectors/` (all subclassing `BaseDetector`):

| Detector          | Finds                                             |
|-------------------|---------------------------------------------------|
| `VectorDetector`  | CPU vector tables (NMI/RESET/IRQ, dispatch tables)|
| `CodeDetector`    | Valid 65816 instruction streams                   |
| `FillDetector`    | Padding / constant fill runs                      |
| `StringDetector`  | ASCII / high-ASCII string regions                 |
| `TableDetector`   | Repeating fixed-stride records                    |
| `PointerDetector` | 2/3-byte pointer arrays                           |

Region maps are persisted per ROM checksum (`core/region_storage.py`), so annotations
survive across sessions and are keyed to the exact image they describe.

## Interfaces

### GUI (primary interface — `romiigs`)

The PySide6 app (`romiigs.app:main`) presents a hex editor, a disassembly view, an
interactive memory map, a structure inspector, a cross-reference panel, and a ROM
comparison view, all sharing the core region model. Auto-comment generation annotates
$C000–$C0FF I/O registers, toolbox calls (`LDX #$xxxx` / `JSL $E10000`), GS/OS and
ProDOS 16 calls, processor-mode (`REP`/`SEP`) changes, and common idioms. The full
keyboard-shortcut table lives in the application README. Optional Ollama/GLM-based AI
annotation (`core/ai_*.py`) is gated behind the `[ai]` extra and auto-skips when no local
Ollama is reachable.

### CLI (`romiigs-cli` + standalone helpers)

The GUI is not required for scripted/CI use. The unified CLI (`romiigs.cli.main:main`)
exposes six subcommands, and several are also published as standalone entry points:

```bash
# Metadata, vectors, and bank-order report
romiigs-cli info ROM03.bin --bank-order-report

# Inspect bytes at a ROM or CPU-mirrored firmware address
romiigs-cli peek ROM03.bin 00:FAE0 --cpu-mirror --length 0x40

# Slice a ROM into banks / components
romiigs-cli slice ROM4.bin --all --output-dir extracted/   # or: romiigs-slice …

# Hex-diff two binaries
romiigs-cli compare original.bin modified.bin --base-addr 0xFF0000   # or: romiigs-compare …

# Check Bank $FF signatures
romiigs-cli signatures bank_FF.bin                                    # or: romiigs-signatures …

# Package / deploy a built ROM
romiigs-cli deploy …                                                  # or: romiigs-deploy …
```

Published entry points (`pyproject.toml` `[project.scripts]`): `romiigs`, `romiigs-cli`,
`romiigs-slice`, `romiigs-compare`, `romiigs-signatures`, `romiigs-deploy`, plus the
`romiigs-gui` alias.

## ROM Format Support

| ROM Version | Size   | Banks   | Notes                                   | Status    |
|-------------|--------|---------|-----------------------------------------|-----------|
| ROM 01      | 128 KB | $FE–$FF | Original Apple IIGS ROM                 | Supported |
| ROM 03      | 256 KB | $FC–$FF | Enhanced ROM (bug fixes)                | Supported |
| ROM 04      | 256 KB | $FC–$FF | Prototype (unreleased) 4-bank ROM       | Supported |
| ROM 05      | TBD    | TBD     | Generic name for a future custom ROM    | Reserved  |
| Prototype variants | var. | var. | e.g. `alpha`, `bt`, `tenspeed` defs   | Supported |

ROM variant definitions and per-bank fingerprints ship as JSON under
`resources/rom_definitions/` (e.g. `rom01.json`, `rom03.json`, `rom04.json`,
`bank_fingerprints.py`), which drive automatic ROM identification.

### Bank $FF firmware components

For 256 KB 4-bank ROMs the firmware bank ($FF) is decomposed into documented components,
detected by signature matching and surfaced in `info`/`slice`:

```
$FF0000  Serial driver              $FF6400  Diagnostics
$FF1C06  AppleTalk patch            $FF7600  Monitor
$FF3400  AD 3.5" disk driver        $FFD000  Applesoft BASIC
$FF5600  SmartPort
CPU vectors: NMI $0003FB (RAM page-3 hook) · RESET $FFFA62 · IRQ $FFC074
```

## Symbol & Definition Data

Symbols and reference data are JSON/Python fact tables under `resources/`, loaded by the
core at runtime — not the flat `.sym` files an earlier draft imagined:

```
resources/
├── extracted_symbols/
│   ├── gs_os.json          # GS/OS call numbers
│   ├── gsfirmware.json     # Firmware equate symbols
│   └── gstoolbox.json      # Toolbox tool numbers / entry points
└── rom_definitions/
    ├── rom01.json / rom03.json / rom04.json …
    ├── *_bank_fc/fd/fe/ff.json   # per-bank component maps
    └── bank_fingerprints.py      # identification fingerprints
```

Authoritative I/O-register names live in `core/hw_registers.py` and
`core/soft_switch_reference.py`; toolbox-call decoding in `core/toolbox_reference.py` /
`core/toolbox_numbers.py`. Listing (`.lst`) files can be imported (`core/lst_parser.py`)
to seed CODE regions and symbols.

## Toolchain Integration & Round-Trip Validation

Two distinct mechanisms live here; the doc keeps them separate because they differ in
maturity.

**`core/roundtrip_validator.py` — size/opcode-consistency check (shipping today).** It walks
a region against its own internal 256-entry 65816 opcode table, tracks `REP`/`SEP` M/X
state, and confirms every opcode is known and the disassembler stayed in phase (each
instruction's computed length is correct). It does **not** currently re-encode operands
through `asmiigs`: the class attribute `ENCODES_OPERANDS` is `False`, and
`_encode_instruction` re-derives only the opcode byte (from the `(mnemonic, mode)` reverse
table) while copying operand bytes straight from the source. So a PASS means "size/opcode
consistent", **not** "reassembles byte-identically". The `asmiigs`-backed byte-identical
re-encode (wiring `_encode_instruction` to the assembler) is planned, not yet built.

```
   size/opcode check (today — no assembler in the loop):
   ROM bytes ──▶ decode via OPCODE_TABLE (M/X-aware size) ──▶ opcode known & in phase?
                                                              └─▶ PASS (size-only) / FAIL

   planned: ROM bytes ──▶ disasm text ──▶ asmiigs ──▶ bytes ──▶ compare == original
```

**`toolchain/build_runner.py` — real `asmiigs` / `linkiigs` bridge.** Used by the rebuild
path (`core/rom_packer.py`, `core/firmware_build.py`), it auto-discovers or is handed
explicit `asmiigs` / `linkiigs` paths and drives them with the correct flags
(`asmiigs -I`/`-D`, `linkiigs --base 0x…`/`--segname`, plus `--rom`/`--rom-fill` for whole-ROM
builds). Rebuilding whole ROMs goes through this bridge; the resulting image can then be
checksummed and re-identified for validation. Note the round-trip validator above does
**not** call `build_runner`.

## Source Layout

```
apps/romiigs/
├── pyproject.toml            # hatchling build; entry points; deps
├── CMakeLists.txt            # registers pytest gates under ctest
├── run.py                    # dev launcher
├── src/romiigs/
│   ├── app.py                # GUI entry point (romiigs / romiigs-gui)
│   ├── core/                 # GUI-agnostic engine (see Architecture)
│   │   └── detectors/        # 6 region detectors + BaseDetector
│   ├── cli/                  # info/peek/slice/compare/signatures/deploy
│   ├── toolchain/            # asmiigs/linkiigs bridge (build_runner.py)
│   └── ui/                   # PySide6: comparison/ editor/ memory_map/
│                             #          toolchain/ widgets/ + main_window
├── tests/                    # pytest suite (42 test modules)
├── resources/                # rom_definitions/ + extracted_symbols/
└── docs/                     # app-level docs (see Related Documentation)
```

## Dependencies

- **Runtime:** Python 3.10+ and `PySide6` / `PySide6-Addons` ≥ 6.6; `tomli`/`tomli-w`.
- **Optional extras** (`pyproject.toml`): `[ai]` → `ollama`; `[dev]` → `pytest`,
  `pytest-qt`, `black`, `ruff`; `[all]` pulls everything for CI. (The 65816
  disassembler is pure-Python, so there is no `[disasm]`/capstone extra.)
- **Sibling tools** (invoked as subprocesses, not linked): `asmiigs`, `linkiigs`.

There is **no** C/C++ dependency and no `nlohmann/json` — those belonged to the abandoned
CLI design.

## Testing & CI

The suite currently **collects 1,286 tests** (~1,268 `def test_` functions across 42
modules). `apps/romiigs/CMakeLists.txt` wires two entries into the top-level Rosetta ctest
gate (**201 registered, 201 passing** (measured 2026-08-29, serial). Two of them are the GS/OS + ORCA source-corpus gates, which need licensed trees this repository cannot ship: without `GSOS_SRC` and `ORCA_AINCLUDE` they exit 77 and CTest records `Skipped`, so a green run on a bare checkout says nothing about them. See *What the test suite actually reports* in `CLAUDE.md` for the qualifications behind the bare number.):

| ctest name     | Selection                          | Rough size | Gate           |
|----------------|------------------------------------|------------|----------------|
| `romiigs_core` | `-m "not gui and not ollama"`      | ~938 tests | default        |
| `romiigs_gui`  | `-m "gui and not ollama"`          | ~347 tests | opt-in (`slow`)|

Both run offscreen (`QT_QPA_PLATFORM=offscreen`) with `--import-mode=importlib` to avoid
the shared-`QApplication` duplicate-module flake. The two gates partition the 1,285
non-`ollama` tests (~938 core + ~347 GUI); the single `ollama`-marked test brings the
collected total to 1,286 and auto-skips when no local Ollama is reachable, so a clean
public checkout still passes. If the Python deps are
not importable at configure time, both gates are **skipped** (a C-only checkout still
configures) — install with `pip install -e apps/romiigs[all]`.

Validation levels: unit tests over each core module; round-trip tests (disassembly
size/opcode-consistency checks — see the round-trip validator above, not yet an
`asmiigs`-backed byte compare); comparison tests over known ROM pairs; and GUI
smoke/interaction tests under `pytest-qt`.

## Status: Proven vs Planned

**Built and tested:**
region classification + 6 detectors, hex editor, native 65816 disassembly with
auto-comments, cross-reference/call-graph analysis, memory-map visualization, structure
inspector, ROM diff + IPS/BPS patch export, ROM slice/pack/rebuild, round-trip
size/opcode-consistency validation, `asmiigs`/`linkiigs` build integration
(`toolchain/build_runner.py`, driving the rebuild path), and optional Ollama AI annotation.

**Planned (not yet implemented):**

- **Plugin framework** — designed but not built; there is no `romiigs.plugins` package
  today. Capabilities occasionally described as "built-in plugins" (signature scanning,
  string finding, checksum validation, IPS/BPS, region detection) currently ship
  **directly in the core** (`core/patch_engine.py`, `core/detection_engine.py`, …). See
  [`apps/romiigs/docs/PLUGIN_DEVELOPER_GUIDE.md`](../../apps/romiigs/docs/PLUGIN_DEVELOPER_GUIDE.md)
  for the proposed architecture.
- **Assembler-backed byte-identical round-trip** — `core/roundtrip_validator.py` currently
  checks size/opcode consistency only (`ENCODES_OPERANDS = False`, operand bytes copied from
  the source). Wiring `_encode_instruction` to `asmiigs` for true byte-level operand
  re-encoding is designed but not yet built.
- **ROM 05 format finalization** — size/bank layout is reserved, not fixed.
- Deeper toolbox reference coverage and additional built-in data structures.

## Related Documentation

- Application README & live metrics: [`apps/romiigs/README.md`](../../apps/romiigs/README.md)
- Region detection internals: [`apps/romiigs/docs/REGION_DETECTION.md`](../../apps/romiigs/docs/REGION_DETECTION.md)
- Data-structure catalog: [`apps/romiigs/docs/DATA_STRUCTURES.md`](../../apps/romiigs/docs/DATA_STRUCTURES.md)
- UI design: [`apps/romiigs/docs/UI_DESIGN.md`](../../apps/romiigs/docs/UI_DESIGN.md)
- AI annotation setup: [`apps/romiigs/docs/AI_SETUP_GUIDE.md`](../../apps/romiigs/docs/AI_SETUP_GUIDE.md)
- Toolbox reference roadmap: [`apps/romiigs/docs/GSTOOLBOX_ROADMAP.md`](../../apps/romiigs/docs/GSTOOLBOX_ROADMAP.md)
- Toolchain architecture: [`ARCHITECTURE.md`](ARCHITECTURE.md)
