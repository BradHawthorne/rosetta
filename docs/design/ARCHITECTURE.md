# Rosetta Architecture

This document is the architecture reference for Project Rosetta: the layered
overview, the component and data-flow diagrams, per-module detail, the build
system, and the validation posture.

- **Product name (public):** Project Rosetta.
- **Canonical version:** `3.0.0` (`CMakeLists.txt` `VERSION 3.0.0`;
  `platform/include/rosetta_version.h` `ROSETTA_VERSION_STRING "3.0.0"`).
  All tool binaries report this synchronized version except `reziigs`, which is
  pinned to `1.0.0`.
- **"v3"** was the *internal* name for this third public-prep rebuild of the tree;
  it ships publicly as version **`3.0.0`** — the major bump marks the full
  reorganization and first public release. Any further release-version bump is
  owner-gated.

**Last reviewed:** July 13, 2026.

---

## Architecture Overview

Rosetta is a modular Apple II family cross-development toolchain. It targets the
Apple IIgs (65816), Apple IIe/IIc (65C02), and Apple II/II+ (6502). It is built
from a small set of shared libraries plus a collection of command-line tools that
compose those libraries into an end-to-end workflow, and it includes an
integrated source-recovery engine, **CIDAR** (Context-Informed Disassembly and
Automated Recovery).

### Shared libraries (`libs/`)

| Library | Role |
|---------|------|
| `lib65816` | 65816 opcode tables, OMF v2.1 reader/writer, symbol tables, CPU-state tracking, and a lightweight simulator. The shared core linked by nearly every tool. |
| `liblink` | Relocation processing, library-archive handling, address assignment, and ExpressLoad generation used by the linker. |
| `libcg` | Shared code generator for `cciigs` and `pciigs`: p-code IR → multi-pass optimizer → 65816 codegen → native peephole → assembly text. Includes DAG and SSA support modules. |
| `libdisk` | ProDOS disk-image creation and file/directory injection for emulator runs. |

### Runtime (`stdlib/runtime/`)

- `rt.s` — **5,620 lines.** The shared runtime library: 16/32/64-bit integer
  arithmetic, Pascal-style I/O, memory management, string and set operations, and
  the SANE floating-point layer (see [Runtime and floating point](#runtime-and-floating-point)).
- `crt0.s` — **79 lines.** C/Pascal startup shim.
- `rt_fixed.s` — **1,453 lines.** A self-contained 16.16 signed fixed-point
  drop-in replacement for the SANE float layer, selected with `-ffixed`. It
  shares the runtime entry-point names (`~FADD`, `~Sin`, …) and the 10-byte stack
  slot ABI so it links in place of `rt.s`'s float ops without caller changes.

### Command-line tools (`apps/`)

There are **13 command-line tools**:

| Tool | Role |
|------|------|
| `asmiigs` | 65816 macro assembler (MPW/ORCA-M-compatible syntax; PHASE/DEPHASE, STRUCT, INCBIN, INCRES, macros, OMF output). |
| `linkiigs` | Linker; consumes OMF and produces linked OMF / ExpressLoad / Tool formats. |
| `deasmiigs` | CIDAR source-recovery engine (51 analysis modules). |
| `reziigs` | Rez-like resource compiler → resource fork. |
| `diskiigs` | ProDOS disk-image tool (create/inspect/inject). |
| `dumpiigs` | Record-level OMF dumper. |
| `fesextract` | GS/OS front-end-surface extractor and contract linter (conformance gate). |
| `cciigs` | C compiler (C89/C99/C11/C23) → `libcg` → `asmiigs` `.s`. |
| `pciigs` | Pascal compiler (ISO 7185 + ORCA-compatible extensions) → `libcg` → `asmiigs` `.s`. |
| `lspiigs` | Language server (diagnostics, completion, symbols, semantic tokens). |
| `runiigs` | Emulator launcher; wraps disk-image build + launch with a boot-image fallback. |
| `rosetta-cli` | Unified `rosetta` wrapper that resolves and dispatches to the sibling tools and runs `rosetta new`. |
| `romiigs` | ROM explorer/editor GUI (Python/PySide6, ~74,538 LOC) with AI-assisted annotation; ships ROM5 support. |

> **Not standalone tools.** `pkgiigs` and `testiigs` are *not* separate
> executables — there is no `apps/pkgiigs` or `apps/testiigs` target, neither is
> registered via `add_subdirectory`, and there is no `rosetta pkg` or
> `rosetta test` subcommand either (the `rosetta` wrapper dispatches only
> `asm`/`link`/`rez`/`disasm`/`cc`/`pc`/`disk`/`run`/`lsp` plus `new`). Test
> execution is driven by CTest and release packaging by CMake/CI
> (`.github/workflows/release.yml`), not by a standalone `*iigs` binary or a
> `rosetta` subcommand. The verifiable toolset is **13 CLI tools + 4 libraries**.

### Typical build flow

```
 .c / .pas ──cciigs/pciigs──▶ .s ──asmiigs──▶ .omf ──linkiigs──▶ linked OMF ──runiigs──▶ disk image ──▶ emulator
                    (via libcg)      (via lib65816)   (via liblink)
```

1. `cciigs` / `pciigs` compile C/Pascal to `asmiigs` assembly (`.s`), or the
   user writes assembly directly.
2. `asmiigs` assembles `.s`/`.asm` → OMF.
3. `linkiigs` links OMF → linked OMF / ExpressLoad / Tool.
4. `runiigs` packages the output into a ProDOS disk image and launches an emulator.

### Source-recovery flow (CIDAR)

1. `deasmiigs` reads a raw binary or OMF input.
2. A flow tracer recursively traces code from the entry points.
3. Multi-pass analysis: CFG, patterns/idioms, inline parameters, jump tables,
   strings, equates, type inference, and naming.
4. An output walker emits structured assembly with equates, typed data, and comments.
5. Optionally (`deasmiigs --validate`), `asmiigs` reassembles the recovered
   source and the result is byte-compared against the original input — an exact
   match by default — to check the round-trip.

---

## Repository layout

```
rosetta_v3/
├── apps/                       # 13 command-line tools
│   ├── asmiigs/                #   assembler (parser, directives, macros, codegen, sigdb)
│   ├── linkiigs/               #   linker CLI (linker.c + main.c)
│   ├── deasmiigs/              #   CIDAR source-recovery engine (51 modules, + src/hw/)
│   ├── reziigs/                #   resource compiler
│   ├── diskiigs/               #   ProDOS disk-image tool
│   ├── dumpiigs/               #   OMF record dumper
│   ├── fesextract/             #   GS/OS front-end contract linter (+ manifests/)
│   ├── cciigs/                 #   C compiler (include/iigs/ owned C headers)
│   ├── pciigs/                 #   Pascal compiler
│   ├── lspiigs/                #   language server
│   ├── runiigs/                #   emulator launcher
│   ├── rosetta-cli/            #   unified `rosetta` wrapper
│   └── romiigs/                #   ROM explorer GUI (Python/PySide6)
│
├── libs/                       # 4 shared libraries
│   ├── lib65816/               #   opcodes, OMF, symbols, cpu_state, simulator
│   ├── liblink/                #   relocation, archive, address, ExpressLoad, tool
│   ├── libcg/                  #   ir, gen, optimize, peephole, dag, ssa, emit_asm
│   └── libdisk/                #   ProDOS disk-image library
│
├── interfaces/                 # Owned interface layer (#68)
│   └── owned/orca/             #   23 re-authored ORCA E16.*/M16.* toolbox equates
│
├── stdlib/                     # Standard library + runtime
│   ├── runtime/                #   rt.s (5,620) · rt_fixed.s (1,453) · crt0.s (79)
│   ├── toolbox/  gsos/         #   toolbox / GS/OS macro sets
│   ├── math/ string/ graphics/ game/ app/ util/ hardware/ prodos/ wozix/
│   ├── primitives/ debug/ examples/
│   └── include/                #   equate include files
│
├── platform/                   # Cross-platform shims
│   ├── include/                #   rosetta_version.h (3.0.0), platform_compat.h,
│   │                           #   dialect_flags.h, getopt_compat.h
│   └── src/getopt.c            #   getopt for MSVC
│
├── data/                       # Owned fact tables
│   └── sigdb.tsv               #   1,329 GS/OS toolbox call signatures
│
├── docs/                       # Documentation (see below)
├── scripts/                    # Python/CMake validation + archaeology helpers
├── tools/                      # gen_tbox.py, verify_sigdb.py, VS Code extension, theme, misc
├── templates/                  # `rosetta new` templates: sys16, cda, nda, tool (+ boot/)
├── validation/                 # Local validation assets (not committed)
├── build/                      # CMake build output
├── .github/workflows/          # ci.yml, release.yml
├── CMakeLists.txt              # Root build config (VERSION 3.0.0)
├── README.md  CHANGELOG.md  ROADMAP.md  CLAUDE.md  AGENTS.md  LICENSE
```

`docs/` is organized into `api/{toolbox,gsos}`, `design/`, `guides/`,
`hardware/`, `internal/`, `reference/`, `rom/`, `rom-knowledge-base/`,
`archive/`, and `gsos/`.

---

## Component diagram

The tools form a dependency stack over the shared libraries. Front ends emit or
consume OMF via `lib65816`; the compilers reach it through `libcg`; the linker
and disk tools add `liblink` and `libdisk`.

```
  User source:  C · Pascal · Assembly · Rez · raw binary / OMF
  ─────────────────────────────────────────────────────────────────────────────

  Front ends
  ┌────────┐ ┌────────┐ ┌────────┐ ┌────────┐ ┌────────┐ ┌────────┐ ┌──────────┐
  │ cciigs │ │ pciigs │ │asmiigs │ │linkiigs│ │reziigs │ │diskiigs│ │ deasmiigs│
  │  (C)   │ │(Pascal)│ │ (asm)  │ │ (link) │ │ (rez)  │ │ (disk) │ │  (CIDAR) │
  └───┬────┘ └───┬────┘ └───┬────┘ └───┬────┘ └───┬────┘ └───┬────┘ └────┬─────┘
      │          │          │          │          │          │           │
      └────┬─────┘          │          │          │          │           │
           ▼                │          │          │          │           │
     ┌───────────┐          │          │          │          │           │
     │   libcg   │          │          │          │          │           │
     │ p-code IR │          │          │          │          │           │
     │ → 65816   │          │          │          │          │           │
     └─────┬─────┘          │          │          │          │           │
           │                │          │          │          │           │
  Core     ▼                ▼          ▼          ▼          │           ▼
  libraries ┌──────────────────────────────────┐  │   ┌──────────────────────┐
            │              lib65816             │  │   │       liblink        │
            │  opcodes · OMF v2.1 · symbols ·   │◀─┼──▶│ relocate · archive · │
            │  cpu_state · simulator            │  │   │ address · ExpressLoad│
            └───────────────────────────────────┘  │   └──────────────────────┘
                                                    ▼
                                          ┌──────────────────┐
                                          │     libdisk      │ ◀── runiigs
                                          │ ProDOS images    │
                                          └──────────────────┘

  Link inputs (owned, re-authored):  stdlib/ runtime + macros   interfaces/owned/ ORCA equates
```

Auxiliary services sit alongside the stack: `lspiigs` (editor language server over
`lib65816`), `dumpiigs` (OMF inspection), `fesextract` (GS/OS conformance gate),
`romiigs` (standalone Python/PySide6 GUI), and `rosetta-cli` (the dispatcher).

---

## Data flow

### Assembly pipeline

```
┌──────────────┐    ┌──────────────┐    ┌──────────────┐    ┌──────────────┐
│ Source File  │───▶│    Parser    │───▶│   Pass 1     │───▶│   Pass 2     │
│ (.s / .asm)  │    │  (tokenize)  │    │ (symbols/PC) │    │  (codegen)   │
└──────────────┘    └──────────────┘    └──────────────┘    └──────┬───────┘
                                                                   │
┌──────────────┐    ┌──────────────┐    ┌──────────────┐           │
│  OMF File    │◀───│  OMF Writer  │◀───│   Segments   │◀──────────┘
│   (.omf)     │    │ (lib65816)   │    │   (code)     │
└──────────────┘    └──────────────┘    └──────────────┘
```

### CIDAR source-recovery pipeline

```
┌──────────────┐    ┌──────────────┐    ┌──────────────┐    ┌──────────────┐
│ Binary/OMF   │───▶│  OMF Reader  │───▶│ Flow Tracer  │───▶│   CFG Build  │
│ (.bin/.omf)  │    │ (lib65816)   │    │ (recursive)  │    │ (call edges) │
└──────────────┘    └──────────────┘    └──────────────┘    └──────┬───────┘
                                                                   │
┌──────────────┐    ┌──────────────┐    ┌──────────────┐           │
│ Inline Param │◀───│   Patterns   │◀───│  Jump Table  │◀──────────┘
│  Detection   │    │ (idiom match)│    │  Detection   │
└──────┬───────┘    └──────────────┘    └──────────────┘
       │
       ▼
┌──────────────┐    ┌──────────────┐    ┌──────────────┐
│ Gap Recovery │───▶│ Validate Code│───▶│    String    │
│              │    │  Regions     │    │  Detection   │
└──────────────┘    └──────────────┘    └──────┬───────┘
                                               │
┌──────────────┐    ┌──────────────┐           │
│   Equate     │◀───│  Label Gen   │◀──────────┘
│ Substitution │    │ (sub_/loc_)  │
└──────┬───────┘    └──────────────┘
       │
       ▼
┌──────────────┐    ┌──────────────┐    ┌──────────────┐
│     Name     │───▶│  Summaries   │───▶│   Output     │
│  Inference   │    │              │    │   Walker     │
└──────────────┘    └──────────────┘    └──────┬───────┘
                                               │
┌──────────────┐    ┌──────────────┐           │
│  Reassembly  │◀───│  Source File │◀──────────┘
│  Validation  │    │    (.s)      │
└──────────────┘    └──────────────┘
```

---

## Owned interface layer (#68)

Rosetta ships **re-authored** IIgs toolbox and GS/OS interface definitions rather
than any vendor SDK. There is **no `sdk/` directory**. The layer has two owned
arms — a C-header arm generated from an owned fact table, plus a set of
re-authored ORCA equates:

- **`data/sigdb.tsv`** — the owned fact table behind the generated C arm:
  **1,329 rows** describing GS/OS toolbox call signatures (kind, toolset, function
  number, 16-bit call word `(func << 8) | toolset`, name, return type, parameters).
- **`interfaces/owned/orca/`** — **23 files** of re-authored, owned ORCA equates
  (12 `E16.*` equate + 11 `M16.*` macro forms: ControlMgr, DialogMgr, EventMgr,
  GSOS, IntMath, LineEdit, MemoryMgr, MenuMgr, MiscTools, QuickDraw, ToolLocator,
  WindowMgr, …). These are interface *facts* (error codes, arithmetic limits,
  record-field offsets) maintained independently of `sigdb.tsv`, not generated
  from it.
- **`apps/cciigs/include/iigs/`** — owned C headers for the compiler
  (`control.h`, `dialog.h`, `event.h`, `gsos.h`, `locator.h`, `memory.h`,
  `menu.h`, `misctool.h`, `quickdraw.h`, `resources.h`, `sound.h`, `types.h`,
  `window.h`, and `tbox.h` with **1,275 prototypes**).

Call numbers and offsets are *facts*, re-authored into Rosetta's own equate and
header formats. The C-header arm is generated from `sigdb.tsv` by
`tools/gen_tbox.py` (emitting `tbox.h`), and `tools/verify_sigdb.py` gates the
fact table's consistency; the ORCA equates are owned, re-authored files, not
output of that generator pipeline. The shipped MVP covers the ORCA and C arms; a
struct-width resolver and Rez/Pascal emitter arms are planned.

```
   data/sigdb.tsv  (1,329 owned toolbox-call signature facts)
            │
      ┌─────┴──────────────┐
      ▼                    ▼
  gen_tbox.py         verify_sigdb.py
  (C arm)             (consistency gate)
      │
      ▼
  apps/cciigs/include/iigs/
  tbox.h + component headers (1,275 protos)

  interfaces/owned/orca/  ──  owned, re-authored ORCA equates
  E16.* / M16.* (23)          (not generated from sigdb.tsv)
```

---

## Module details

### lib65816

| Module | Purpose |
|--------|---------|
| `opcodes.c` | 65816 instruction encode/decode across the full 256-entry opcode table and its addressing modes. |
| `omf.c`, `omf_records.c` | OMF v2.1 file I/O (segments, records). |
| `symbols.c` | Symbol-table management (add/get/resolve). |
| `cpu_state.c` | M/X flag tracking for instruction sizing. |
| `sim.c`, `sim_mem.c` | Lightweight 65816 simulator + memory model. |
| `util.c`, `lib65816.c` | Utilities and library entry surface. |

### asmiigs

The assembler is split into a parser, an ingest/file-stack layer, a directive
system (grouped into `dir_control`, `dir_data`, `dir_segment`, `dir_structure`,
`dir_symbol`, `dir_rosetta`), a macro preprocessor (`macro_preproc.c`,
`macros.c`), expression evaluation, code generation, symbol scoping
(`symscope.c`), listing output, MLI-call checking, and the `sigdb.c` interface to
the owned signature table. Syntax is MPW/ORCA-M-compatible.

### linkiigs / liblink

`linkiigs` is a thin CLI (`linker.c` + `main.c`) over `liblink`, which carries the
linking logic: `address.c` (address assignment), `relocation.c` (relocation
processing), `archive.c` (library archives), `expressload.c` (ExpressLoad), and
`tool.c` (Tool-format output).

### libcg (shared code generator)

| Module | Purpose |
|--------|---------|
| `ir.c` | P-code IR builder. |
| `optimize.c` | Multi-pass p-code optimizer. |
| `gen.c` | P-code → 65816 code generation. |
| `dag.c`, `ssa.c` | DAG construction and SSA support for optimization. |
| `peephole.c` | Native 65816 peephole. |
| `emit_asm.c` | Assembly-text output. |

### deasmiigs (CIDAR) — 51 modules

The engine lives in `apps/deasmiigs/src/` (50 modules) plus `src/hw/io_patterns.c`.

**Core analysis:** `disasm.c` (disassembly, flow tracing, inline-param detection,
gap recovery), `cfg.c` (control-flow graph / call edges), `output.c` (multi-format
output — ASM with equates/summaries/sections, JSON, DOT, HTML), `main.c` (CLI +
pipeline orchestration).

**Pattern recognition & naming:** `patterns.c`, `luma_patterns.c`, `luma_idioms.c`,
`luma_synonyms.c`, `name_inference.c` (pattern-based function naming).

**Equate & symbol systems:** `luma_equates.c` (Apple II/IIgs hardware and I/O
equates), `prodos8.c` (ProDOS 8 MLI + ROM entry points), `symbol_lookup.c`,
`user_symbols.c`, `project.c` (`.dproj` persistence), `symbolic_annotate.c`.

**Data & string analysis:** `strings.c`, `jump_tables.c`, `switch_case.c`, `structs.c`.

**Control flow & dataflow:** `dataflow.c`, `liveness.c`, `const_prop.c`,
`expr_simplify.c`, `loops.c`, `dead_code.c`, `tail_calls.c`.

**Function analysis:** `func_analysis.c`, `func_signature.c`, `call_analysis.c`,
`stack_frame.c`, `stack_analysis.c`, `stack_depth.c`, `export_analysis.c`.

**Type & context analysis:** `type_inference.c`, `hw_context.c`, `opt_hints.c`,
`hw/io_patterns.c`.

**P-code / bytecode analysis:** `pcode_analysis.c`, `pcode_disasm.c`,
`pcode_format.c`, `pcode_opcodes.c`.

**Platform databases:** `toolbox_db.c` (IIgs Toolbox call identification),
`gsos_db.c` (GS/OS system-call database).

**AI integration:** `ai_assist.c` (assisted naming/description), `ollama.c`
(Ollama HTTP client).

**Output & validation:** `ir.c`, `pseudocode.c` (C-like pseudocode), `validate.c`
(round-trip validation), `inspect.c` (OMF inspection), `compare.c` (binary compare),
`xref.c` (cross-reference analysis).

### reziigs / dumpiigs / fesextract

- `reziigs`: `lexer.c` → `parser.c` → `types.c` → `encoder.c` → `output.c` (resource fork).
- `dumpiigs`: `dump.c` + `main.c` — record-level OMF dump for inspection.
- `fesextract`: standalone C11 source reader (no `lib65816`/`liblink` dependency)
  that freezes a hashable GS/OS **front-end contract** and gates a build against
  it; the committed gate is its self-contained `--selftest` (ctest
  `fes_selftest`). The canonical key is `callword = (func << 8) | toolset`.

---

## Runtime and floating point

Floating point in `rt.s` is **not** a stub layer. The runtime emits genuine
**SANE Extended** (80-bit / 10-byte) floating-point operations and dispatches them
to the IIgs **FP816** toolset via the standard entry sequence:

```
        PEA  <opword>          ; e.g. $0000 FOADD, $0002 FOSUB, $0004 FOMUL, $0006 FODIV
        LDX  #$090A            ; toolset $0A (SANE), FP816 function
        JSL  $E10000           ; IIgs toolbox dispatch
```

Operands are the shared 10-byte stack slots; comparison, integer↔extended
conversion (`FOZ2X`), and transcendental helpers follow the same dispatch model.

For code that must avoid the SANE dependency (or the toolbox call overhead),
`rt_fixed.s` provides a **16.16 signed fixed-point** alternative selected with
`-ffixed`. It occupies the same 10-byte slots (only the low 4 bytes are
significant; the rest are zero padding), reuses the runtime entry-point names, and
links as a drop-in replacement — the caller's ABI is unchanged.

---

## Build system

### CMake structure

The root `CMakeLists.txt` (`VERSION 3.0.0`) adds the libraries and tools via
`add_subdirectory`:

```
CMakeLists.txt (root, VERSION 3.0.0)
├── libs/lib65816   → lib65816   (shared core: opcodes, OMF, simulator)
├── libs/liblink    → liblink    (relocation, archives, ExpressLoad)
├── libs/libcg      → libcg      (p-code IR → 65816 codegen)
├── libs/libdisk    → libdisk    (ProDOS disk images)
├── apps/cciigs     → cciigs     (links libcg, lib65816)
├── apps/pciigs     → pciigs     (links libcg, lib65816)
├── apps/asmiigs    → asmiigs    (links lib65816)
├── apps/linkiigs   → linkiigs   (links lib65816, liblink)
├── apps/deasmiigs  → deasmiigs  (links lib65816)
├── apps/dumpiigs   → dumpiigs   (links lib65816)
├── apps/reziigs    → reziigs    (links lib65816)
├── apps/lspiigs    → lspiigs    (links lib65816)
├── apps/diskiigs   → diskiigs   (links libdisk)
├── apps/runiigs    → runiigs
├── apps/rosetta-cli→ rosetta    (unified wrapper)
├── apps/romiigs    → (Python/PySide6, tested via ctest)
└── apps/fesextract → fesextract (standalone C11, --selftest gate)
```

### Platform support

| Platform | Compiler | Status |
|----------|----------|--------|
| Windows | MSVC 2022 | Supported |
| Windows | MinGW | Supported |
| Linux | GCC/Clang | Supported |
| macOS | Clang | Supported |

CI runs on Windows, macOS, and Linux (`.github/workflows/ci.yml`), with optional
sanitizers on Linux; `release.yml` builds release artifacts.

---

## Validation and correctness

- **Test gate: **201 registered, 201 passing** (measured 2026-08-29, serial). Two of them are the GS/OS + ORCA source-corpus gates, which need licensed trees this repository cannot ship: without `GSOS_SRC` and `ORCA_AINCLUDE` they exit 77 and CTest records `Skipped`, so a green run on a bare checkout says nothing about them. See *What the test suite actually reports* in `CLAUDE.md` for the qualifications behind the bare number.** A clean
  `cmake -B build -DCMAKE_BUILD_TYPE=Release` followed by `ctest -N` reports
  **`Total Tests: 126`**. Some tests skip-gracefully on a clean public checkout
  when their private fixtures are absent (fuzz corpus, disk-image title fixtures,
  OMF conformance corpus) and still count as passing, so the public number is
  201/201. One determinism test (`asmiigs_determinism`) is a `-j` parallel flake
  and passes serial; **public CI should run serial.**
- **Deterministic, byte-exact OMF.** The assembler and linker are validated for
  byte-identical, reproducible output (`scripts/check_byte_diff.cmake`,
  `check_determinism.cmake`, `omf_compare.py`).
- **CIDAR round-trip (opt-in).** `deasmiigs --validate` reassembles the recovered
  source with `asmiigs` and byte-compares it against the original input — an exact
  byte match by default, with `--validate-size-only` available as a lenient
  fallback — to *verify* the round-trip on a given input, not to guarantee that
  all recovery is byte-faithful.
- **Full-system reproduction (proven).** The public assembler + linker have been
  validated end-to-end against a demanding real target: a re-authored,
  GS/OS-compatible system kernel assembles (16/16 units), links with zero
  unresolved references, passes structural verification, and reproduces the
  recorded golden hashes byte-for-byte. That target's image is retained for
  internal validation only and is not part of the shipped toolchain.

---

## Version history

| Version | Date | Key changes |
|---------|------|-------------|
| 3.0.0 (current) | 2026-07-15 | First public release. Public-prep ("v3") reorg into `apps/`/`libs/`; owned interface layer (#68) replaces any SDK; `dumpiigs` and `fesextract` added; runtime grown to `rt.s` 5,620 lines with real SANE Extended FP816 dispatch and `rt_fixed.s` fixed-point option; 201/201 test gate; full-system byte-exact reproduction proven. |
| 2.3.0 | 2026-03-01 | ext32 ISA (26 named mnemonics), `STRUCT`/`INCBIN`/`INCRES` directives, `&RGB565`/`&RGB888` expression functions, disassembler ext32 awareness. |
| 2.2.0 | 2026-02-20 | Hardening iterations, shared runtime, full compile-link pipeline, archaeology tools, BLOAD xref. |
| 2.1.2 | 2026-02-14 | `cciigs` C compiler, `pciigs` Pascal compiler, `libcg` shared backend. |
| 2.1.1 | 2026-01-18 | `reziigs`, stdlib, AI decompiler, validation framework. |
| 2.1.0 | 2026-01-05 | PHASE, BRAS, ternary, expression functions. |
| 2.0.0 | 2025-12-31 | Modular rewrite, MPW-compatible syntax. |
| 1.0.0 | 2025-12-01 | Initial release. |

> `3.0.0` is the first public-launch version (the "v3" reorganization). Any
> further release-version bump is an owner decision.

---

## Cross-cutting concerns

- **`diskiigs` monolith.** `apps/diskiigs/src/main.c` is a ~9,300-line single
  translation unit (`diskiigs_util.c` split off only ~280 lines). It remains the
  most concentrated review surface in the tree.
- **OMF model locality.** `lib65816` owns the canonical OMF model; `liblink`
  carries linking-side OMF/archive structures. Keeping the two definitions from
  drifting is an ongoing discipline.
- **Parser/LSP parity.** `asmiigs` and `lspiigs` must agree on parsing defaults
  (e.g. local-label prefix conventions) so editor diagnostics match the
  assembler.
