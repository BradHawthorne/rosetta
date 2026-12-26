# ROM Reassembly Pipeline

End-to-end workflow for reverse-engineering an Apple IIgs ROM image and
rebuilding it from re-authored source. The pipeline pairs the Python
**`romiigs`** ROM explorer (analysis, annotation, source export, packing, and
round-trip checking) with the C reassemblers **`asmiigs`** (65816 assembler)
and **`linkiigs`** (OMF linker / ROM-mode placer).

> **Status convention.** Each stage below is marked with its maturity so the
> reader can distinguish shipped behavior from roadmap. See
> [Current Status](#current-status) for the consolidated matrix. The two most
> important caveats: (1) ROM *reassembly* is analysis-grade — the round-trip
> validator currently proves *size/opcode* consistency, not byte-identical
> operand re-encoding (see [Stage 8](#stage-8-validation-original-vs-rebuilt));
> (2) the `asmiigs`/`linkiigs` reassemblers are independently proven byte-exact
> on the owned GS/OS kernel build, so the assembler/linker back end itself is
> trusted even while the ROM operand-encode arm is still landing.

## Tooling map

| Layer | Tool | Language | Role |
|-------|------|----------|------|
| Analysis front end | `romiigs` | Python (PySide6 GUI + CLI) | Disassemble, annotate, export source, pack, validate |
| Assembler | `asmiigs` | C (`lib65816`) | Re-authored `.aii` source → relocatable OMF |
| Linker / ROM placer | `linkiigs` | C (`liblink`) | OMF → linked OMF or sparse binary ROM image |

## Pipeline Overview

```
┌─────────────────────────────────────────────────────────────────────────┐
│                        ROM DEVELOPMENT PIPELINE                         │
└─────────────────────────────────────────────────────────────────────────┘

┌─────────┐    ┌──────────┐    ┌────────────┐    ┌─────────┐    ┌─────────┐
│ ROM.bin │───▶│ Disasm   │───▶│ AI Annot.  │───▶│ Editor  │───▶│ Export  │
│         │    │ (romiigs)│    │ (Ollama)   │    │ (GUI)   │    │ (.aii)  │
└─────────┘    └──────────┘    └────────────┘    └─────────┘    └────┬────┘
     ▲                                                               │
     │                                                               ▼
┌────┴────┐    ┌──────────┐    ┌────────────┐    ┌─────────┐    ┌─────────┐
│ Validate│◀───│ ROM Pack │◀───│ linkiigs   │◀───│  .omf   │◀───│ asmiigs │
│ (diff)  │    │(RomPacker│    │ (--rom)    │    │         │    │         │
└─────────┘    └──────────┘    └────────────┘    └─────────┘    └─────────┘
```

The top row runs inside `romiigs` (analysis → annotated source). The bottom row
is the reassembly path: `asmiigs` and `linkiigs` turn the exported source back
into an image, `romiigs`'s packer assembles banks, and the validator diffs the
result against the reference.

## Stage 1: Disassembly (bin → disasm)

**Tool:** `romiigs` (Python) — *shipped*

### Input
- ROM binary file (128 KB, 256 KB, or larger)
- ROM definition JSON (auto-detected by byte signatures)

### Process
1. Load ROM and identify the ROM family — the shipped GS ROMs (ROM 00, ROM 01,
   ROM 03) plus ROM5 custom/packed builds — via `rom_definitions.py`
2. Apply the region map (CODE, DATA_BYTE, DATA_WORD, …)
3. Disassemble with 65816 M/X-flag mode tracking
4. Detect function boundaries via RTS/RTL/RTI
5. Generate cross-references

### Output
- In-memory disassembly (`DisasmLine` objects)
- Region-map annotations
- Symbol table (labels, entry points)

### Key Files
- `apps/romiigs/src/romiigs/core/disasm.py` — disassembler
- `apps/romiigs/src/romiigs/core/region_map.py` — region classification
- `apps/romiigs/src/romiigs/core/rom_definitions.py` — ROM family / bank definitions
- `apps/romiigs/src/romiigs/core/xref.py` — cross-reference analysis

---

## Stage 2: AI Annotation (disasm → annotated)

**Tool:** `romiigs` AI engine + Ollama-served LLM — *shipped (optional)*

### Input
- Disassembled lines
- Reference documentation (toolbox `.md` files, loaded by `ai_docs_loader.py`)
- Hardware register definitions

### Process
1. Chunk code by function/bank boundary — up to
   `MAX_INSTRUCTIONS_PER_CHUNK = 64` instructions per chunk
2. Build context (component, known symbols, surrounding code)
3. Send to the model via the Ollama async client with few-shot examples
4. Parse the JSON response (address → comment) and semantic-validate it
5. Persist to `~/.romiigs/ai_annotations/{md5_hex}.json`
   (resumable session checkpoints under `.../checkpoints/`)

### Output
- Per-instruction comments explaining "why", not "what"
- Function summaries
- Block-level descriptions

### Key Files
- `apps/romiigs/src/romiigs/core/ai_annotation.py` — orchestrator
- `apps/romiigs/src/romiigs/core/ai_prompt_builder.py` — prompt construction
- `apps/romiigs/src/romiigs/core/ai_response_parser.py` — response parsing
- `apps/romiigs/src/romiigs/core/ai_annotation_storage.py` — annotation/checkpoint store

---

## Stage 3: Manual Editing (annotated → modified)

**Tool:** ROM Explorer GUI (`romiigs`) / any text editor — *shipped*

### Input
- Annotated disassembly

### Process
1. Review AI annotations; accept / reject / edit
2. Add or modify code
3. Fix bugs, add features
4. Update comments

### Output
- Modified source with annotations

### Key Files
- `apps/romiigs/src/romiigs/ui/editor/disasm_view.py` — visual editor
- `apps/romiigs/src/romiigs/ui/widgets/annotation_panel.py` — review UI

---

## Stage 4: Export to Source (annotated → .aii)

**Tool:** `romiigs` source exporter — *shipped*

### Input
- Annotated disassembly lines
- Symbol table

### Process
1. Emit assembler directives (MACHINE, LONGA, …)
2. Emit the equates section
3. Emit segments with ORG addresses
4. Format instructions (label, opcode, operand, comment)
5. Handle data regions (DC.B, DC.W, DC.L)

### Output
- `.aii` files (AsmIIgs source, re-authored — **not** verbatim vendor source)
- `.s` files (CA65 syntax)
- `.lst` listing (human-readable)

### Formats Supported
| Format  | Extension | Target assembler        |
|---------|-----------|-------------------------|
| AsmIIgs | `.aii`    | `asmiigs` (Rosetta) / MPW |
| CA65    | `.s`      | ca65 (cc65)             |
| Listing | `.lst`    | Human-readable          |

### Key Files
- `apps/romiigs/src/romiigs/core/source_export.py` — export engine
  (`AsmIIgsExporter`, `CA65Exporter`, listing exporter)

---

## Stage 5: Assembly (source → OMF)

**Tool:** `asmiigs` (Rosetta toolchain) — *shipped, byte-proven on GS/OS kernel*

### Input
- `.aii` assembly source files
- Include files (equates, macros)

### Command
```bash
asmiigs -o output.omf input.aii
```

### Process
1. Parse 65816 assembly
2. Generate relocatable object code
3. Create segment headers
4. Emit relocation records

### Output
- OMF object file with segments

### Key Points
- Preserve ORG addresses in segment headers
- Emit correct relocation records for address references
- Support the M65816 directives (LONGA, LONGI, SEG, ORG)

---

## Stage 6: Linking (OMF → linked OMF / binary)

**Tool:** `linkiigs` (Rosetta toolchain) — *shipped*

### Input
- One or more OMF object files
- Library files (`-l`)

### Command
```bash
# Standard linking
linkiigs -o output.omf input1.omf input2.omf

# ROM mode — sparse segment placement
linkiigs --rom --format binary --warn-bank-cross \
    -o output.bin input.omf
```

### ROM Mode Features
- `--rom` — enable sparse segment placement
- `--rom-size SIZE` — output size (auto from highest address if omitted)
- `--rom-fill BYTE` — fill byte for gaps (default `0xFF`)
- `--format FORMAT` — `omf`, `binary`, `s16`, `expressload`, or `tool`
- `--base ADDR` — base load address (default `0x0000`)
- Segments are placed at their ORG addresses (not concatenated)
- Overlaps become warnings, not errors

### Output
- Linked OMF or binary ROM image

### Key Files
- `apps/linkiigs/src/linker.c` — linker core
- `apps/linkiigs/include/linkiigs.h` — API / options

---

## Stage 7: ROM Packing (linked → final ROM)

**Tool:** `romiigs` `RomPacker` (`core/rom_packer.py`) — *shipped*

### Input
- Linked binaries for each bank / component
- Reference ROM (for gap-filling untouched regions)

### Process
1. Create 64 KB bank buffers
2. Place components at their overlay addresses:
   - Bank `$FF`: serial, diagnostics, monitor, slot ROMs, Applesoft
   - Banks `$FC`–`$FE`: Toolbox
3. Gap-fill unmodified regions from the reference
4. Combine banks into the final image (e.g. 256 KB)
5. Verify reset vectors

### Overlay Addresses (Bank `$FF`, ROM 01 layout)
| Component     | Address | Size   |
|---------------|---------|--------|
| serial.bin    | `$0000` | ~7 KB  |
| atpatch.bin   | `$1C00` | ~6 KB  |
| AD35drvr.bin  | `$3400` | ~9 KB  |
| Smartport.bin | `$5600` | ~3.5 KB|
| diag.bin      | `$6400` | ~4.5 KB|
| monitor.bin   | `$7600` | ~18 KB |
| C1xx.bin      | `$C100` | 256 B  |
| C2xx.bin      | `$C200` | 256 B  |
| C5xx.bin      | `$C500` | 256 B  |
| C7xx.bin      | `$C700` | 256 B  |
| Applesoft.bin | `$D000` | ~12 KB |
| Reset vectors | `$FFFC` | 4 B    |

Component addresses come from the per-ROM bank definitions
(`resources/rom_definitions/rom01_bank_ff.json`, etc.).

### Output
- Complete ROM image (e.g. 256 KB)

### Key Files
- `apps/romiigs/src/romiigs/core/rom_packer.py` — `RomPacker.build_packed_rom()`
- `apps/romiigs/src/romiigs/cli/deploy.py` — split a packed image into per-chip
  flash binaries (`romiigs-cli deploy`)

---

## Stage 8: Validation (original vs rebuilt)

**Tool:** `romiigs` round-trip validator + binary comparator — *partial (see below)*

### Input
- Original ROM (or sliced component)
- Rebuilt ROM / component

### What is validated today
- **`RoundTripValidator` (size-only).** `ENCODES_OPERANDS = False`: the current
  `_encode_instruction` echoes the original bytes, so a PASS proves the
  disassembler computed the correct instruction **size/opcode** (the stream
  stays in phase and every opcode is in `OPCODE_TABLE` with the right
  M/X-aware length). It does **not** yet prove byte-level re-encoding of
  operands.
- **`compare_bin` (byte diff).** `romiigs-cli compare a.bin b.bin` performs the
  true byte-for-byte comparison between two images and reports differing
  regions with context.

### Planned
- Wire `_encode_instruction` to `asmiigs` so `RoundTripValidator` verifies
  full byte-identical operand re-encoding (Phase 2, steps 4/5). When that
  lands, `ENCODES_OPERANDS` flips to `True`.

### Output
- Validation report (PASS/FAIL)
- Difference locations

### Key Files
- `apps/romiigs/src/romiigs/core/roundtrip_validator.py` — size/opcode validator
- `apps/romiigs/src/romiigs/cli/compare_bin.py` — `romiigs-compare` byte diff

---

## Round-Trip Verification

To build confidence in the pipeline (component-level walk):

```bash
# 1. Slice the reference ROM into components
romiigs-cli slice rom.bin --output-dir components/

# 2. Disassemble + export a component  (GUI / library API — there is no
#    `romiigs-cli disasm` subcommand; use the ROM Explorer or the
#    disasm.py + source_export.py engine)

# 3. (AI annotation happens in the GUI or a batch job)

# 4. Reassemble
asmiigs -o monitor.omf monitor.aii

# 5. Link at the component's ROM address
linkiigs --rom --format binary --base 0xFF7600 -o monitor_rebuilt.bin monitor.omf

# 6. Compare byte-for-byte
romiigs-cli compare components/monitor.bin monitor_rebuilt.bin
```

> **Interpreting the result.** A clean `romiigs-cli compare` at step 6 is the
> authoritative byte-identity check. The `RoundTripValidator` (Stage 8) is a
> complementary *size/opcode* sanity pass; it does not yet assert byte identity
> on its own (`ENCODES_OPERANDS = False`).

**Available `romiigs-cli` subcommands:** `info`, `peek`, `slice`, `compare`,
`signatures`, `deploy`. (Disassembly, annotation, and source export are driven
from the GUI or the Python API, not a CLI subcommand.)

---

## Component / Segment Detection in Binaries

Closing the loop requires locating component boundaries inside a raw ROM. This
is **implemented** by the detection engine (`DetectionEngine` +
`core/detectors/`), not a future stub.

### Detection Methods

1. **Signature scanning** — known byte patterns and fingerprints at component
   starts (`resources/rom_definitions/bank_fingerprints.py`; validated by
   `romiigs-cli signatures`).
2. **Code-flow analysis** — trace execution from the reset/interrupt vectors,
   identify function boundaries, and separate code from data.
3. **Reference comparison** — diff against a known reference ROM to find
   matching regions and version differences (`compare_bin`).
4. **Component fingerprinting** — hash known components and search for matches,
   handling relocated code.

### Implementation
- `apps/romiigs/src/romiigs/core/detection_engine.py` — `DetectionEngine`
  (`run_all()`, `run_single()`) orchestrating the detector suite
- `apps/romiigs/src/romiigs/core/detectors/` — `code_detector`,
  `vector_detector`, `pointer_detector`, `string_detector`, `table_detector`,
  `fill_detector` (each extends `base.BaseDetector`)
- `apps/romiigs/src/romiigs/core/component.py` — component model
- `apps/romiigs/resources/rom_definitions/bank_fingerprints.py` — Bank `$FF`
  component fingerprints

`romiigs-cli info <rom> --components` reports the detected Bank `$FF` components.

---

## Current Status

### Working
- [x] Disassembly (`romiigs`)
- [x] AI annotation (`romiigs` + Ollama-served LLM)
- [x] Source export (`.aii`, `.s`, `.lst`)
- [x] Component / segment detection in binaries (`DetectionEngine` + detectors)
- [x] ROM packing (`RomPacker`)
- [x] Linker ROM mode (`linkiigs --rom`)
- [x] Byte-diff validation (`romiigs-cli compare` / `compare_bin`)
- [x] `asmiigs` + `linkiigs` proven byte-exact on the owned GS/OS kernel build

### In Progress
- [ ] Byte-identical operand re-encoding in `RoundTripValidator`
      (wire `_encode_instruction` → `asmiigs`; flips `ENCODES_OPERANDS` to `True`)
- [ ] Full automated ROM round-trip validation

### Planned
- [ ] IDE integration
- [ ] Automatic rebuild on source change
- [ ] CI for ROM builds
