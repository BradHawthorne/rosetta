# Rosetta Reference

This document consolidates configuration, guides, and operational reference material for
Project Rosetta (version **3.0.0**). For canonical current-state status, see `docs/STATUS.md`.

**Last verified against the source tree:** July 14, 2026.


## Toolchain Configuration

**Last reviewed:** July 14, 2026

`rosetta` can read a `rosetta.toml` file from the repository root to resolve tool paths.
Use `rosetta.toml.example` as a starting point.

### Example
```
[toolchain]
bin_dir = "C:/Rosetta/bin"
asmiigs = "C:/Rosetta/bin/asmiigs.exe"
linkiigs = "C:/Rosetta/bin/linkiigs.exe"
reziigs = "C:/Rosetta/bin/reziigs.exe"
deasmiigs = "C:/Rosetta/bin/deasmiigs.exe"
runiigs = "C:/Rosetta/bin/runiigs.exe"
lspiigs = "C:/Rosetta/bin/lspiigs.exe"
```

### Resolution order
1) `toolchain.<tool>` in `rosetta.toml`  
2) `toolchain.bin_dir` + tool name  
3) cached path in `rosetta.cache`  
4) sibling binaries near the wrapper or `bin/`  
5) `PATH`

### Cache
When a tool is found, the wrapper writes `rosetta.cache` in the repo root.  
You can delete it anytime to force a re‑scan.

### Related environment variables
- `RUNIIGS_BOOT_IMAGE`: Optional boot image path for `runiigs` when `--boot` is not provided.
- `ROSETTA_HOME`: Root that `rosetta` searches for `templates/` (used by `rosetta new`)
  and for `bin/<tool>`. Set it to a `cmake --install` prefix or to a source checkout.
  It is only needed when neither is discoverable from the executable's own directory:
  `rosetta` already looks at its own directory, its parents, and `share/rosetta` under
  an install prefix. Ledger CLI-01 — this override worked but was documented nowhere.

## Assembler pipe binding

With no override, `|` follows the dialect of the file it is written in (ledger ASM-178,
[ASM_DIALECTS.md](reference/ASM_DIALECTS.md)): a file classified ORCA/APW by its own directives
reads `|` as the ORCA shift, an MPW IIGS file reads it as bitwise OR, an undecided include inherits
its includer and an undecided main input is MPW. A macro body uses the dialect of the file that
defined it. `asmiigs --bind-pipe=mpw` binds every file to bitwise OR.
`--bind-pipe=orca` selects the ORCA source assembler's signed-count shift at
multiplication precedence. For example, `2+3|2` evaluates to 14 and
`$12345678|-16` evaluates to `$1234` in ORCA mode. Counts are signed: positive
counts shift left, and negative counts shift arithmetically right according to
the ORCA assembler's 32-bit constant rules. This source operation differs from
the logical-right shift used by the OMF linker expression operator.

An explicit pipe binding overrides `--dialect-orca` and `ROSETTA_DIALECT_ORCA`.
Binding names must be exactly `orca` or `mpw`, ignoring case. The ingest report
records the effective pipe binding and the source of the selection.

`++` and `--` follow the same per-file dialect (ledger ASM-180): an ORCA/APW file reads `5--3` as
5-(-3) = 8 and `5++3` as 8, an MPW IIGS file reads them as XOR and OR. `--bind-pipe` moves only `|`;
`--dialect-orca` makes every file ORCA. The ingest report gives `bindings.plus_minus_pairs`.

A bitwise, multiply or divide operator whose operand is a relocatable or imported address is a
located error (ledger ASM-179): a load-file relocation can only add the load address, optionally
shifted, so the value cannot be represented. Use `>>8`, `>>16`, `<`, `>` or `^`. Labels of a
fixed-ORG segment and TEMPORG labels are known numbers and are allowed.

In an ORCA/APW file a character constant may be delimited by `'` or `"` and keeps its first four
characters (ORCA/M 2.0 p. 315; ledger ASM-182). In every dialect an operand the parser cannot read,
including a dangling operator such as `5+`, is an error in instructions, EQU/GEQU and the data
directives, never a silent 0 (ledger ASM-183).

The current source evaluator supports complete, proven absolute pipe
expressions, including forward absolute EQUs. A relocatable or imported operand
`F|N` whose left side is one factor (`label|-16`, `+(label)|-16`, `helper|-8`) is emitted as the
relocation of `F>>N`. Other relocatable, PC-derived and hidden/canceled dependencies are refused
before output; general symbolic pipe emission remains under development. The master switch
enables implemented ORCA features and does not establish complete ORCA/M
compatibility. Macro-time ORCA pipe expressions in AIF, macro IF/ELSEIF/WHILE,
SETA/SETB and numeric macro functions are rejected before output because that
evaluator does not yet implement the selected semantics. Ordinary source IF and
expanded instruction/data operands use the supported source evaluator. Quoted
pipes, logical `||` and unary address forcing do not trigger this refusal.
Explicit `--bind-bang` and `--bind-colon` overrides are rejected as unimplemented.

## Macro argument policy for mixed source

`_MACRO_ARGS ORCA`, `_MACRO_ARGS MPW` and `_MACRO_ARGS DEFAULT` select the
argument grammar captured by subsequent macro definitions in the current file.
ORCA decodes ordinary quoted parameters as character values, escapes matching
delimiters during interpolation, and groups parenthesized comma lists. MPW keeps
raw source tokens. `SYSOPR` keeps the complete raw operand in either mode.

Use repeatable `--macro-args=orca:<file>` or `--macro-args=mpw:<file>` options
to seed an existing include without editing it. Paths are exact files, relative
to the process working directory or absolute, and must be readable. Windows
matches normalized absolute spellings without distinguishing letter case;
junction/symlink aliases are not guaranteed to match the same spelling.
There is no basename, directory or wildcard matching.

A source declaration overrides that file's seed; DEFAULT restores its seed.
Each include starts with its own policy and returning restores the caller's
policy. Declarations inside macro expansions and conflicting file mappings are
errors. The whole-unit ORCA switch selects ORCA arguments by default. With no
explicit selection, existing raw arguments and legacy grouping remain in use.
Pipe binding is independent. General nested expansion is re-entrant (ledger
ASM-85); the `ROSETTA_MACRO_REENTRANT` switch was removed by ASM-184.

Current limits are 16 captured argument slots (including implicit label/suffix
slots), 511 source bytes per captured argument, 511 character bytes when
serialized, 2047 source bytes after interpolation and 1023 bytes per expanded
line. Overflow is a located error before output. These implementation limits
are not a statement of the original ORCA assembler's limits.

## Directory Structure

**Version**: 3.0.0
**Updated**: July 14, 2026

The tree is organized into two top-level source trees: `apps/` (13 command-line tools) and
`libs/` (4 shared libraries). Tools link against the libraries; the libraries have no
dependency on the tools.

### Architecture Overview

```
                              apps/  — 13 command-line tools
 ┌─────────┬──────────┬───────────┬─────────┬──────────┬───────────────────┐
 │ asmiigs │ linkiigs │ deasmiigs │ reziigs │ diskiigs │ dumpiigs          │
 │ (65816  │ (OMF     │ (CIDAR    │ (Rez    │ (disk    │ (record-level OMF │
 │  asm)   │  link)   │  recover) │  compile│  image)  │  dumper)          │
 ├─────────┼──────────┼───────────┼─────────┼──────────┼───────────────────┤
 │ cciigs  │ pciigs   │ fesextract│ lspiigs │ runiigs  │ rosetta-cli       │
 │ (C      │ (Pascal  │ (GS/OS FES│ (LSP    │ (emulator│ (unified `rosetta`│
 │  compile│  compile)│  linter)  │  server)│  launch) │  wrapper)         │
 ├─────────┴──────────┴───────────┴─────────┴──────────┴───────────────────┤
 │ romiigs — PySide6 ROM explorer/editor GUI (Python; incl. ROM5 support)   │
 └─────────────────────────────────────────────────────────────────────────┘
                                   │  link against
       ┌───────────────┬──────────┴────────┬────────────────────┐
       ▼               ▼                   ▼                    ▼
 ┌────────────┐  ┌────────────┐   ┌──────────────────┐  ┌────────────┐
 │ libcg      │  │ liblink    │──▶│ lib65816         │  │ libdisk    │
 │ (p-code IR │  │ (reloc /   │   │ (opcodes · OMF · │  │ (ProDOS /  │
 │  → 65816   │  │  archives /│   │  symbols ·       │  │  disk-     │
 │  codegen)  │  │  Express-  │   │  cpu_state ·     │  │  image     │
 │            │  │  Load)     │   │  simulator)      │  │  I/O)      │
 └────────────┘  └────────────┘   └──────────────────┘  └────────────┘
        libs/ — 4 shared libraries (liblink → lib65816 is the only inter-library dependency;
        libcg and libdisk are independent). See the Dependency Graph below for per-tool links.
```

`stdlib/` (assembly macro library + 65816 runtime) is source shipped to end-user projects,
not a build-time dependency of the tools.

Tool roles at a glance:
- `asmiigs` (MPW-dialect 65816 assembler) + `linkiigs` (OMF/ExpressLoad linker)
- `deasmiigs` (CIDAR source-recovery / disassembly engine)
- `reziigs` (Rez resource compiler) + `dumpiigs` (record-level OMF dumper)
- `diskiigs` (ProDOS / 2MG / WOZ / NIB / NuFX disk-image tool) over `libdisk`
- `cciigs` (C compiler, C89/C99/C11/C17/C23) + `pciigs` (Pascal compiler, ISO 7185 +
  ORCA-compatible extensions), both over the `libcg` code-generator backend
- `fesextract` (GS/OS front-end-surface extractor / contract linter)
- `lspiigs` (language server) + `runiigs` (emulator launcher) + `rosetta-cli` (the
  `rosetta` wrapper) + `romiigs` (PySide6 ROM explorer/editor GUI)

> Testing (`ctest`) and any packaging helpers are driven through the build and the `rosetta`
> wrapper / scripts; there are **no** separate `pkgiigs` or `testiigs` executables.

### Project Structure

```
rosetta/
├── libs/                       # Shared libraries (4)
│   ├── lib65816/               # 65816 CPU / OMF / simulator core (9 modules)
│   │   ├── include/            # Public headers (lib65816.h, *_opcodes.h,
│   │   │                       #   *_omf.h, *_omf_records.h, *_symbols.h,
│   │   │                       #   *_cpu.h, *_sim.h, *_util.h)
│   │   ├── src/
│   │   │   ├── opcodes.c       # Instruction encoding/decoding
│   │   │   ├── omf.c           # OMF v2.1 file I/O
│   │   │   ├── omf_records.c   # OMF record-level codec
│   │   │   ├── symbols.c       # Symbol table management
│   │   │   ├── cpu_state.c     # M/X flag tracking
│   │   │   ├── sim.c           # 65816 simulator
│   │   │   ├── sim_mem.c       # Simulator memory model
│   │   │   ├── util.c          # Common utilities
│   │   │   └── lib65816.c      # Library facade
│   │   └── tests/
│   ├── libcg/                  # p-code IR → 65816 code generator (7 modules)
│   │   └── src/                # ir.c, dag.c, ssa.c, gen.c, optimize.c,
│   │                           #   peephole.c, emit_asm.c
│   ├── liblink/                # Relocation / archives / ExpressLoad (6 modules)
│   │   └── src/                # address.c, archive.c, relocation.c,
│   │                           #   expressload.c, tool.c, liblink.c
│   └── libdisk/                # ProDOS / disk-image library (1 module: disk.c)
│
├── apps/                       # Command-line tools (13)
│   ├── asmiigs/                # Cross-assembler (25 modules)
│   │   └── src/                # main.c, assembler.c, parser.c, expressions.c,
│   │                           #   codegen.c, macros.c, macro_preproc.c,
│   │                           #   directives.c + dir_{control,data,segment,
│   │                           #   structure,symbol,rosetta,disabled}.c,
│   │                           #   ingest.c, resolve.c, listing.c, filestack.c,
│   │                           #   symscope.c, sigdb.c, mli_check.c,
│   │                           #   debug_info.c, debug_extensions.c, getopt.c
│   ├── linkiigs/               # Linker (2 modules: main.c, linker.c)
│   ├── deasmiigs/              # CIDAR source-recovery engine (51 modules)
│   │   ├── include/hw/         # Hardware definitions (iigs_hardware.h,
│   │   │                       #   softswitch_regs.h, …)
│   │   └── src/                # disasm.c, cfg.c, loops.c, patterns.c,
│   │                           #   toolbox_db.c, gsos_db.c, ir.c, validate.c,
│   │                           #   ai_assist.c + ollama.c (optional local-LLM
│   │                           #   naming assist), … (51 .c modules total)
│   ├── reziigs/                # Resource compiler (6 modules)
│   │   ├── src/                # main.c, lexer.c, parser.c, types.c,
│   │   │                       #   encoder.c, output.c
│   │   └── includes/Types.r    # Rez type definitions
│   ├── diskiigs/               # Disk-image utility CLI (2 modules; over libdisk)
│   ├── dumpiigs/               # Record-level OMF dumper (2 modules: dump.c, main.c)
│   ├── fesextract/             # GS/OS front-end-surface extractor / contract linter
│   ├── cciigs/                 # C compiler, C89/C99/C11/C17/C23 (7 modules)
│   │   ├── include/iigs/       # Owned C headers (gsos.h, quickdraw.h, memory.h,
│   │   │                       #   menu.h, window.h, control.h, dialog.h,
│   │   │                       #   event.h, tbox.h, …) — generated from data/sigdb.tsv
│   │   └── src/                # scanner.c, preproc.c, parser.c, types.c,
│   │                           #   symbols.c, sema.c, main.c
│   ├── pciigs/                 # Pascal compiler, ISO 7185 + ORCA ext (6 modules)
│   │   └── src/                # scanner.c, parser.c, types.c, symbols.c,
│   │                           #   sema.c, main.c
│   ├── lspiigs/                # Language server (9 modules)
│   ├── runiigs/                # Emulator launcher
│   ├── rosetta-cli/            # Unified `rosetta` wrapper (main.c)
│   └── romiigs/                # PySide6 ROM explorer/editor GUI (Python;
│                               #   ~74,500 LOC; incl. ROM5 support)
│
├── stdlib/                     # Assembly macro library + 65816 runtime (source-shipped)
│   ├── runtime/                # rt.s (5,620 lines) + crt0.s (79) + rt_fixed.s (1,453)
│   ├── toolbox/                # Toolbox call macros (*.macros.asm)
│   ├── math/  string/  debug/  graphics/  game/  app/  hardware/
│   ├── primitives/  prodos/  util/  wozix/  gsos/  include/  examples/
│   └── rosetta.macros.asm      # Umbrella include
│
├── interfaces/owned/orca/      # Owned ORCA E16/M16 equates (23 files, #68 pipeline)
├── data/                       # Owned data facts (sigdb.tsv, …) → interface generators
│
├── platform/include/           # Shared project headers
│   ├── rosetta_version.h       # Version definitions (ROSETTA_VERSION_STRING "3.0.0")
│   ├── platform_compat.h       # Cross-platform compatibility
│   ├── dialect_flags.h         # Assembler dialect flags
│   └── getopt_compat.h         # getopt shim
│
├── docs/                       # Documentation
│   ├── STATUS.md  REFERENCE.md  README.md  INDEX.md
│   ├── api/  rom/  gsos/        # Owned GS/OS + ROM reference
│   ├── guides/  reference/  design/  hardware/
│   └── internal/               # Internal planning & audit docs
│
├── scripts/                    # Helper scripts (boot-image fetch, validation, tooling)
├── validation/                 # Validation scenarios/references (reference source tree is
│                               #   a private fixture, not shipped)
├── templates/                  # Project templates (sys16/cda/nda/tool)
│   └── boot/                   # Optional boot image placeholder
├── tools/vscode-rosetta/       # VS Code extension
│
├── .github/workflows/          # CI/CD (release.yml — multi-platform builds)
│
├── CMakeLists.txt              # Root build configuration (hierarchical)
├── README.md                   # Project overview
├── CHANGELOG.md                # Version history
├── ROADMAP.md                  # Forward plan
└── LICENSE                     # MIT License
```

### Component Summary

Module counts are C source files under each component's `src/` (`.c` modules); `romiigs`
is a Python application and is sized in LOC.

| Component | Kind | Purpose | Modules |
|-----------|------|---------|---------|
| **lib65816** | library | 65816 CPU / OMF / simulator core | 9 |
| **libcg** | library | p-code IR → 65816 code generator | 7 |
| **liblink** | library | Relocation / archives / ExpressLoad | 6 |
| **libdisk** | library | ProDOS / disk-image library | 1 |
| **asmiigs** | tool | 65816 cross-assembler | 25 |
| **linkiigs** | tool | OMF linker | 2 |
| **deasmiigs** | tool | CIDAR source-recovery engine | 51 |
| **reziigs** | tool | Rez resource compiler | 6 |
| **diskiigs** | tool | Disk-image utility | 2 |
| **dumpiigs** | tool | Record-level OMF dumper | 2 |
| **fesextract** | tool | GS/OS front-end-surface / contract linter | 1 |
| **cciigs** | tool | C compiler (C89/C99/C11/C17/C23) | 7 |
| **pciigs** | tool | Pascal compiler (ISO 7185 + ORCA ext.) | 6 |
| **lspiigs** | tool | Language server | 9 |
| **runiigs** | tool | Emulator launcher | 1 |
| **rosetta-cli** | tool | Unified `rosetta` wrapper | 1 |
| **romiigs** | tool | PySide6 ROM explorer/editor GUI | ~74,500 Py LOC |
| **stdlib** | source | Assembly macro library + 65816 runtime | 16 subdirs |

Totals: **13 command-line tools + 4 shared libraries.** `pkgiigs` and `testiigs` are **not**
separate executables — testing runs under `ctest` (201/201 serial; see below).

### Build System

The project uses CMake with a hierarchical structure: the root `CMakeLists.txt` defines the
project (`VERSION 3.0.0`) and registers each library and tool via `add_subdirectory`; every
library and tool carries its own `CMakeLists.txt`.

- `CMakeLists.txt` (root) — defines project, registers subdirectories, wires the test suite
- `libs/lib65816/CMakeLists.txt` — builds the 65816/OMF/simulator library
- `libs/libcg/CMakeLists.txt` — builds the code-generator library
- `libs/liblink/CMakeLists.txt` — builds the linking library (links lib65816)
- `libs/libdisk/CMakeLists.txt` — builds the disk-image library
- `apps/asmiigs/CMakeLists.txt` — assembler (links lib65816)
- `apps/linkiigs/CMakeLists.txt` — linker (links lib65816 + liblink)
- `apps/deasmiigs/CMakeLists.txt` — source-recovery engine (links lib65816)
- `apps/reziigs/CMakeLists.txt` — resource compiler (links lib65816)
- `apps/dumpiigs/CMakeLists.txt` — OMF dumper (links lib65816)
- `apps/fesextract/CMakeLists.txt` — FES extractor / linter
- `apps/cciigs/CMakeLists.txt` — C compiler (links libcg + lib65816)
- `apps/pciigs/CMakeLists.txt` — Pascal compiler (links libcg + lib65816)
- `apps/diskiigs/CMakeLists.txt` — disk utility (links libdisk)
- `apps/lspiigs/CMakeLists.txt` — language server
- `apps/runiigs/CMakeLists.txt` — emulator launcher
- `apps/rosetta-cli/CMakeLists.txt` — wrapper CLI
- `apps/romiigs/CMakeLists.txt` — packages the PySide6 GUI

The full suite runs **201 registered, 201 passing** (measured 2026-08-29, serial). Two of them are the GS/OS + ORCA source-corpus gates, which need licensed trees this repository cannot ship: without `GSOS_SRC` and `ORCA_AINCLUDE` they exit 77 and CTest records `Skipped`, so a green run on a bare checkout says nothing about them. See *What the test suite actually reports* in `CLAUDE.md` for the qualifications behind the bare number. under `ctest` (run serial for CI; a
couple of determinism tests are `-j` parallel-flaky). Some tests skip-gracefully when their
private fixtures are absent on a clean public checkout, so the public count stays 201/201.

### Dependency Graph

```
lib65816 (no dependencies)
    │
    ├── asmiigs     (lib65816)
    ├── deasmiigs   (lib65816)
    ├── reziigs     (lib65816)
    ├── dumpiigs    (lib65816)
    ├── fesextract  (lib65816)
    ├── lspiigs     (lib65816)
    └── liblink     (lib65816)
            │
            └── linkiigs (lib65816 + liblink)

libcg (no dependencies)
    │
    ├── cciigs (libcg + lib65816)
    └── pciigs (libcg + lib65816)

libdisk (no dependencies)
    │
    └── diskiigs (libdisk)

runiigs      (standalone; launches an external emulator)
rosetta-cli  (standalone wrapper; dispatches to the sibling tools)
romiigs      (standalone Python/PySide6 application)
```

## Project Templates Guide

**Last reviewed:** July 14, 2026

Rosetta includes several project templates to jumpstart Apple IIgs development.

You can copy templates manually or use the wrapper:
```bash
rosetta new sys16 MyApp
```

### Available Templates

#### 1. System 16 Application (`sys16`)
**Location:** `templates/sys16/`
**Use Case:** Standard desktop applications (GS/OS).
**Features:**
- Sets up Memory Manager and Toolbox.
- Basic event loop structure.
- Clean shutdown sequence.

**Usage:**
```bash
cp -r templates/sys16 my_app
cd my_app
asmiigs main.s -o my_app.sys16
```

#### 2. Classic Desk Accessory (`cda`)
**Location:** `templates/cda/`
**Use Case:** Utilities accessible via Command-Control-Esc interrupt menu.
**Features:**
- Correct CDA header structure.
- Register save/restore boilerplate.
- Data bank management.

**Usage:**
```bash
cp -r templates/cda my_cda
cd my_cda
asmiigs main.s -o my_cda
## Copy to */SYSTEM/DESK.ACCS/ on boot disk
```

#### 3. New Desk Accessory (`nda`)
**Location:** `templates/nda/`
**Use Case:** Desktop accessories accessible via the Apple menu.
**Features:**
- Complete dispatch table (Open, Close, Action, Init, etc.).
- Global data management.
- Window handling skeleton.

**Usage:**
```bash
cp -r templates/nda my_nda
cd my_nda
asmiigs main.s -o my_nda
## Copy to */SYSTEM/DESK.ACCS/ on boot disk
```

#### 4. Tool / Command (`tool`)
**Location:** `templates/tool/`
**Use Case:** ProDOS 16 / GS/OS tool ($B3/$B5 style) and command-line-style programs.
**Features:**
- Minimal load-file entry and exit.
- Skeleton suitable for utilities that do not put up a desktop.

**Usage:**
```bash
rosetta new tool my_tool
```

### Best Practices

1.  **Unique Names:** Change the `KEEP` directive label and the string in the header to avoid conflicts.
2.  **Resource Compilation:** For `sys16` and `nda`, consider creating a `resources.r` file and using `reziigs` to compile resources, then link them.
3.  **Memory ID:** NDAs and CDAs receive a User ID at startup. Always store this for memory allocation calls.

## Standard Library Reference

**Last reviewed:** July 14, 2026

The Standard Library (`stdlib/`) provides macros for Apple IIgs development.

### Usage

To use a module, include it in your assembly file:

```asm
    INCLUDE 'stdlib/toolbox/memory.macros.asm'
    INCLUDE 'stdlib/math/fixed16.macros.asm'
```

### Modules

#### Toolbox Wrappers (`stdlib/toolbox/`)

These macros wrap standard IIgs Toolbox calls, handling stack pushes for you.

| File | Description | Key Macros |
|------|-------------|------------|
| `memory.macros.asm` | Memory Manager | `_NewHandle`, `_DisposeHandle` |
| `quickdraw.macros.asm` | QuickDraw II | `_MoveTo`, `_LineTo`, `_DrawString` |
| `windows.macros.asm` | Window Manager | `_NewWindow`, `_CloseWindow` |
| `menus.macros.asm` | Menu Manager | `_InsertMenu`, `_MenuSelect` |
| `events.macros.asm` | Event Manager | `_GetNextEvent`, `_EventAvail` |
| `control.macros.asm` | Control Manager | `_NewControl`, `_TrackControl` |
| `dialog.macros.asm` | Dialog Manager | `_Alert`, `_ModalDialog` |
| `sound.macros.asm` | Sound Tools | `_FFStartSound`, `_SysBeep` |
| `toollocator.macros.asm` | Tool Locator | `_TLStartUp`, `_LoadTools` |

Additional toolbox wrappers ship for the ADB, List, Print, Resource, Scrap, Text,
Miscellaneous, and Compression managers (`adb`, `list`, `print`, `resource`, `scrap`,
`text`, `misc`, `compression` `.macros.asm`).

#### Math (`stdlib/math/`)

| File | Description | Key Macros |
|------|-------------|------------|
| `math16.macros.asm` | 16-bit Integer | `Add16`, `Sub16`, `Mul16`, `Div16` |
| `fixed16.macros.asm` | 16.16 Fixed Point | `FP_ADD`, `FP_MUL`, `FP_SIN` |
| `trig.macros.asm` | Trigonometry (fixed-point) | `Sin16`, `Cos16` |
| `vector2d.macros.asm` | 2D Vector Math | `Vec2_Add`, `Vec2_Dot` |
| `bezier.macros.asm` | Bézier curves | `Bezier_Eval` |
| `random.macros.asm` | Random Numbers | `_Random` |

The fixed-point macros are backed by `stdlib/runtime/rt_fixed.s` (1,453 lines), a 16.16
drop-in that mirrors the SANE float entry-point names (`~FADD`, `~Sin`, …). True
floating-point routines call real 80-bit SANE Extended arithmetic via FP816
(`LDX #$090A` / `JSL $E10000`) — they are not stubs.

#### Strings (`stdlib/string/`)

| File | Description | Key Macros |
|------|-------------|------------|
| `pascal.macros.asm` | Pascal Strings | `PStrCopy`, `PStrCat`, `PStrLen` |
| `string.macros.asm` | General strings | `StrCopy`, `StrLen`, `StrCat` |
| `strconv.macros.asm` | String conversion | `IntToStr`, `HexToStr`, `StrToInt` |

#### Debugging (`stdlib/debug/`)

| File | Description | Key Macros |
|------|-------------|------------|
| `debug.macros.asm` | General Debugging | `_Assert`, `_Trace`, `_DebugPrint` |
| `console.macros.asm` | Console output | `_ConsolePrint`, `_ConsoleHex` |
| `profile.macros.asm` | Cycle profiling | `_ProfileStart`, `_ProfileStop` |
| `overlay.macros.asm` | Debug overlay | `_OverlayText` |

#### Other categories

`stdlib/` additionally provides higher-level building blocks:
`graphics/`, `game/`, `app/`, `hardware/`, `primitives/`, `prodos/`, `util/`, and `wozix/`,
plus GS/OS call macros in `gsos/`, shared equates in `include/`, and worked examples in
`examples/`. The umbrella `stdlib/rosetta.macros.asm` pulls in the common set.

### Macro Naming Convention

*   `_ToolName`: Direct wrapper for Toolbox call (pushes args, calls dispatcher).
*   `OpName`: Standard library operation (e.g., `Add16`).
*   `FP_Op`: Fixed-point math operation.

## LSP Guide

**Last reviewed:** July 14, 2026

`lspiigs` provides language‑server features for 65816 assembly.

### Run the server
```sh
rosetta lsp
```
or
```sh
lspiigs
```

The server communicates over stdio using JSON‑RPC 2.0 (LSP).

### Editor integration (VS Code)
Use the extension in `tools/vscode-rosetta/`. It launches `lspiigs` and wires the language features into the editor.

Configuration options (VS Code settings):
- `rosetta.lsp.serverPath` (default: `lspiigs`)
- `rosetta.lsp.args` (array of extra arguments)

After copying the extension, run `npm install` inside `tools/vscode-rosetta/` to install
the LSP client dependency.

### Features
- Diagnostics on open/change
- Completion with resolve (mnemonics + directives)
- Hover information for mnemonics
- Go to definition (labels)
- Document symbols + workspace symbols
- Formatting (tabs → spaces, trailing whitespace trimmed)
- Semantic tokens (labels, mnemonics, directives, numbers, strings, comments)
- Semantic token range requests are supported (`textDocument/semanticTokens/range`)

### Synchronization
By default the server advertises incremental sync. You can force full sync with:
```
LSPIIGS_SYNC=full
```
Valid values: `full`, `incremental`.

If your editor only sends full updates, set `LSPIIGS_SYNC=full`.

### Cancellation
`$/cancelRequest` is honored; canceled requests receive `Request cancelled`.

### Troubleshooting
- If diagnostics are noisy for macros, check that macros are defined; unknown macros are reported as warnings.
- If hover is blank, ensure you are hovering over a mnemonic token (labels are not currently expanded).

## Disk Image Format Notes

**Last reviewed:** July 14, 2026

`libdisk` creates and edits ProDOS disk images for emulator runs.

### Supported formats
- **PO** (ProDOS order): raw 512‑byte blocks.
- **2MG / 2IMG**: Apple II universal disk image format with header.

### Block device notes
`diskiigs info` reports Apple partition map entries for block devices (SmartPort/HDV) when present, with basic filesystem hints (ProDOS/HFS).

### diskiigs scan helpers
- `diskiigs woz-scan <file.woz> [--all] [--csv FILE] [--sector-csv FILE] [--export-tracks DIR] [--export-bits DIR]` — track anomaly scan with optional per‑sector CSV and raw bitstream export.
- `diskiigs nib-scan <file.nib> [--all] [--csv FILE] [--sector-csv FILE] [--export-tracks DIR]` — nibble track scan with optional per‑sector CSV.
- `diskiigs shk-info <file.shk|sdk> [--scan]` — NuFX header/record summary and optional raw signature scan.
- `diskiigs shk-list <file.shk|sdk>` — list NuFX records and thread metadata with format/class/kind hints.
- `diskiigs shk-extract <file.shk|sdk> <output_dir> [--scan] [--scan-only] [--records <file.csv|jsonl>]` — extract NuFX record threads (stored + Huffman Squeeze + LZW/1 + LZW/2 + Unix compress) and optionally scan for embedded 2IMG/WOZ payloads; CRC‑16 warnings are emitted when available; `--records` writes per‑thread metadata.
- `diskiigs woz-convert ... --order dos|prodos|auto` and `diskiigs nib-convert ... --order dos|prodos|auto` — override output ordering when converting (warns on extension/order mismatch).
- `diskiigs woz-extract-track <file.woz> <track> <output.nib>` — export aligned track nibs for inspection.
- `diskiigs format <disk.2mg|po> [size_blocks] [volume]` — alias for `create`.

### 2MG header handling
The reader expects:
- Header length at offset `0x08` (little‑endian).
- Format/flags at `0x0C` (low 16 bits = format; high 16 bits = flags).
- Block count at `0x10`, data size at `0x14`, data offset at `0x18`.
- Comment offset/length at `0x1C`/`0x20` (if present).
- Optional header CRC32 stored at `0x3C` (if non‑zero, it is validated).

When saving 2MG, Rosetta writes a 64‑byte header, format=ProDOS, data offset=64, and a header CRC32.
If a comment or creator data payload is present, it is written after the disk data and referenced from the header.

### DOS‑order conversion
For 140K images marked as DOS order (format 0), data is converted into ProDOS order on load. Other sizes are treated as linear.

### 2MG payload routing
- DOS 3.3/3.2 commands (`dos33-*`, `dos32-*`) accept 2MG containers and operate on the embedded payload.
- NIB commands (`nib-*`) accept 2MG containers when format=2 (nib payload).

### File storage types
`libdisk` supports:
- **Seedling** (≤ 512 bytes)
- **Sapling** (< 128 KB, single index block)
- **Tree** (≥ 128 KB, master + index blocks)

### Directory handling
`libdisk` traverses ProDOS directory blocks and supports:
- Add file
- Delete file
- Rename file

Subdirectories are supported for traversal and creation (paths like `DIR/FILE`), including:
- `libdisk_make_dir()` to create nested directories
- `libdisk_delete_path()` to delete files or directories (recursive)

## Ops and Troubleshooting

**Last reviewed:** July 14, 2026

### Build Issues

#### CMake can't find tools
- Ensure you configured from the repo root.
- On Windows, prefer `cmake -B build -G "Visual Studio 17 2022"` or `-G "MinGW Makefiles"`.
- If binaries are not on PATH, set `toolchain.bin_dir` in `rosetta.toml`.

#### MinGW build fails to link
- Confirm `gcc`/`g++` are in PATH.
- Clean and reconfigure: `rm -r build-mingw` then re-run CMake.

### LSP Issues

#### VS Code doesn't start the server
- Run `npm install` inside `tools/vscode-rosetta/`.
- Set `rosetta.lsp.serverPath` to the full path of `lspiigs`.
- Verify `lspiigs` runs from a terminal (`lspiigs` or `rosetta lsp`).

#### No diagnostics or completions
- Check file language mode is **MPW Assembly**.
- Ensure the file extension matches `.s`, `.asm`, `.i`, or `.macros`.

### Emulator Boot Issues (`runiigs`)

#### Disk is not bootable
- Provide a boot image: `rosetta run --boot <path> build/app.sys16`
- Or set `RUNIIGS_BOOT_IMAGE`.
- Use `scripts/fetch_boot_image.sh` / `.ps1` to populate `templates/boot/boot.2mg`.

#### Emulator not found
- Set `ROSETTA_EMULATOR` or pass `--emulator`.
- `GSplus` is the default probe name on PATH.

### Validation Suite

`scripts/run_validation.sh` drives `deasmiigs` round-trip checks against a local reference
source tree. The tree itself is a private fixture and is **not** shipped in the repo.

#### Missing reference source tree
- Place your reference source tree under `validation/source/` (the default), or
- Set `ROSETTA_MPW_DIR=/path/to/source` to point elsewhere.
- If neither is present, the script reports the missing directory and exits.

#### Override assembler path
```
TESTIIGS_ASMIIGS=/path/to/asmiigs scripts/run_validation.sh
```

#### Validation strictness (`deasmiigs`)
- `deasmiigs --validate` performs an **exact-byte** round-trip comparison by default.
- `--validate-exact` is retained as a no-op for backward compatibility (it is now the default).
- `--validate-size-only` selects the lenient size-only comparison.

#### Assembler env var (validation scripts)
- The validation scripts read `TESTIIGS_ASMIIGS` to locate the assembler binary.

#### Linker output formats (`linkiigs`)
- `--format` selects the output: `omf` (standard OMF load file, default), `binary`, `s16`,
  `expressload`, or `tool`. `-E`/`--expressload` adds an ExpressLoad header (System 5.0+);
  `-T`/`--tool NUMBER` emits a tool file with the given (non-zero) tool number.
- The linker self-checks its OMF load-file output (`OMFCHECK PASS`/`FAIL`). This standard-OMF
  path is the one proven to build the owned GS/OS kernel byte-identically (see below).
- In automation, treat any linker `Warning:` (duplicate symbol, unresolved reference,
  auto-bank-advance, bank crossing) as significant and fail the build on unexpected ones.

### Acceptance: owned GS/OS kernel build

The public toolchain has a standing end-to-end acceptance target: `asmiigs` + `linkiigs`
assemble and link an owned GS/OS kernel and reproduce the recorded reference build
**byte-identically** (all sources assemble, link resolves with zero unresolved references,
structural verification passes, and the emitted kernel segments match their recorded golden
hashes). This exercises the standard OMF path above on a full-size real-world target and is
run as internal validation. The owned OS image itself is not part of this repository.
