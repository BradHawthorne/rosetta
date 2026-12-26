# Rosetta Toolchain Roadmap

**Document Version**: 2.1.0
**Created**: December 2025
**Updated**: 2026-07-14
**Current Version**: v3.0.1
**Status**: **HISTORICAL PLANNING DOCUMENT — not current status.**

> This roadmap records the plan as it stood on 2026-07-14. It is retained for its
> reasoning and its decision history, not as a description of the present. Its own closing
> line already admits it "represents the vision for Rosetta Toolchain v2.x development", and several
> of its currency notes have since been falsified — including the claim at the
> *Deferred/Won't-do* entry that `testiigs` and `pkgiigs` "ship as `rosetta` sub-commands",
> which is not true in either direction (they are not executables and there are no such
> sub-commands).
>
> For current status use [`docs/STATUS.md`](docs/STATUS.md); for the current defect list
> use
> the maintainer audit ledger in the private development repository.
> The "126/126 CTest serial" figure below was superseded on 2026-08-28, and again on
> 2026-08-29 after the remediation: the measured
> figure is 154 of 155, and the difference is a registration defect rather than a
> regression — see STATUS.md for the four qualifications that matter.

Public-prep. Toolchain baseline complete (13 CLI tools + 4 libraries); owned toolbox/GS-OS interfaces generated from owned facts; differential validation bar met internally. Remaining work is packaging, documentation, and distribution for the public release (maintainer-gated).

---

## Strategic direction

Rosetta Toolchain's development follows an empirical, validation-driven methodology.
Rebuilt modules are held to byte-or-process-identical output against the
original binaries; any intentional divergence must carry a documented evidence
chain (original-is-buggy, fix-works-forward, fix-doesn't-break-backward, value
justification); and modernization is limited to syntax-only changes (named
equates, structs, scoped labels) with feature/logic/mechanics parity as the
non-negotiable bar. Source-recovery accuracy is tuned against ground-truth
names, and regressions are caught by a growing fixture corpus.

## Milestone sequence

- **M0 - Toolchain baseline** (done) - all 13 command-line tools (asmiigs,
  linkiigs, deasmiigs, reziigs, diskiigs, dumpiigs, fesextract, cciigs, pciigs,
  lspiigs, runiigs, rosetta-cli, romiigs) and 4 shared libraries (lib65816,
  libcg, liblink, libdisk) build with the CTest suite green (201/201 serial) and
  audit remediation complete.
- **M0.5 - Differential testing infrastructure** (done) - an emulator/simulator
  harness plus core boot + toolchain smoke tests and a framework for adding
  community-reported fixtures on demand. Fixture-dependent tests skip gracefully
  on a clean public checkout, so the headline number stays 201/201.
- **M1 - Canonical byte-identical round-trip** (met, internal) - the toolchain
  reassembles and relinks a complete real-world 65816 operating-system codebase
  byte-for-byte against its reference build (assemble clean, link with zero
  unresolved references, output hashes match the recorded goldens). This is the
  internal validation bar; the reference image itself is not part of the public
  distribution.

The public-release bar is empirical rather than a feature checklist: the
toolchain is proven when it can process a real-world Apple IIgs code corpus end
to end (assemble, link, and reproduce byte-identical output) with published
accuracy metrics -- now demonstrated internally -- and is ready to ship once that
is joined by user documentation, binary distribution, contributor
infrastructure, and reproducible builds.

---

## Current Snapshot

This roadmap remains useful for strategic direction, but current execution state is tracked in:
- `docs/STATUS.md` (canonical status)
- `docs/DEBUGGING_HARDENING_STATUS.md` (hardening tracker)

Recent milestones:
1. **cciigs C compiler complete**: C89/C99/C11/C23 front-end → libcg shared backend → asmiigs .s output, with sigdb-driven lowering of C calls to typed toolbox glue via `<iigs/tbox.h>` (~1,275 prototypes). ~203 e2e tests passing.
2. **pciigs Pascal compiler complete**: ISO 7185 + ORCA-compatible extensions → libcg shared backend → asmiigs .s output. 201 e2e tests passing.
3. **libcg shared code generator**: P-code IR, 6-pass optimizer, 65816 codegen, native peephole. Used by both compilers.
4. **Shared runtime library**: `rt.s` (~5,600 lines) + `crt0.s` (SANEStartUp/ShutDown). Full compile→assemble→link pipeline for integer and float programs. `rt_fixed.s` (~1,450 lines) is a 16.16 fixed-point drop-in for SANE float (`-ffixed`).
5. **SANE support**: real FP816-backed floating point (not stubs), float codegen, and float e2e tests.
6. **Owned toolbox/GS-OS interfaces**: ORCA E16/M16 equates (`interfaces/owned/orca/`, 23 files) and cciigs C headers (`apps/cciigs/include/iigs/`) generated from owned facts (`data/sigdb.tsv`, 1,329 rows) -- call numbers and offsets are re-authored, not copied.
7. **CIDAR source-recovery engine (deasmiigs)**: 51 modules; BLOAD cross-reference report, inline string auto-detection, memory-range xref.
8. **Additive OMF-writer features** (default-OFF, byte-identical when unset): SUPER inter-segment compaction, wide-relocation escalation, ORG honoring, and an EXPR/LEXPR reader leg -- see `CHANGELOG.md`.

Resolved blockers (historical):
1. ~~False-pass behavior in validation wrappers~~ — DONE.
2. ~~Strict validation semantics by default~~ — DONE.
3. ~~Cross-tool environment/interop alignment~~ — DONE (unified to `TESTIIGS_ASMIIGS`).
4. ~~End-to-end program compilation for cciigs/pciigs~~ — DONE (shared runtime).
5. ~~SANE floating-point support~~ — DONE (real FP816).

Public-prep focus:
- User documentation, binary distribution, contributor infrastructure, and reproducible builds for the public release (Brad-gated).
- Continue growing the real-title corpus for diskiigs/CIDAR regression confidence.

---

## Recent Releases

The current version is **v3.0.0** (in development): additive, default-OFF OMF and
compiler features layered on the 2.2.0 base, so every default invocation stays
byte-identical to 2.2.0. See [CHANGELOG.md](CHANGELOG.md) for full detail. The
dated entries below are historical release notes.

### v2.2.0 (February 20, 2026)

Major additions:
- **SANE Phase 1**: Float codegen, 20 SANE tool call stubs, SANEStartUp/ShutDown, 20 float e2e tests
- **19 hardening iterations** (8-26): 65+ bugs, zero remaining. CRITICAL PLX flag clobber fix.
- **CIDAR BLOAD xref**: `--bload-report` and `--memory-xref` for game data archaeology
- **Shared runtime**: rt.s (~3,700 lines) + crt0.s, full compile→assemble→link pipeline (integer + float)
- **cciigs**: 152 e2e tests passing
- **pciigs**: 115 e2e tests passing
- **10/10 CIDAR stress tests**: All score 5/5

### v2.1.2+ (February 15, 2026)

- **cciigs**: Complete C compiler (C89/C99/C11/C23) with libcg shared backend
- **pciigs**: Complete Pascal compiler (ISO 7185 + ORCA-compatible extensions) with libcg shared backend
- **libcg**: New shared code generator library (p-code IR → 65816 assembly)
- **CIDAR iteration 19**: Quality convergence — iterative name propagation, branch label naming, AI naming
- **Project reorganization**: Root files moved to proper subdirectories; 50/50 tests passing

### v2.1.2+ (January 22, 2026)

Maintenance updates:
- LSP integration tests and Windows CI guard for stray LSP processes
- Boot image helper scripts and template placeholder docs
- `libdisk` directory creation and recursive delete support documented
- Documentation refresh across README and docs
- `pkgiigs` minimal workflow (init + local install)
- VS Code extension LSP client bootstrap
- Validation assets placeholder and env‑based scripts

### v2.1.2 (January 20, 2026)

Cross-platform CI compatibility fixes:
- Renamed `getopt.h` to `getopt_compat.h` to avoid system header conflicts
- Fixed POSIX compatibility for `strcasecmp`, `strncasecmp`, `strdup`
- Fixed `io_patterns.c` platform detection
- Resolved `symbol_type_t` naming conflict with lib65816

### v2.1.1 (January 18, 2026)

New features added:
- **reziigs**: Complete resource compiler for Apple IIgs Rez files
- **stdlib**: Standard macro library (174 files, 83,000+ lines)
- **AI decompilation**: Ollama LLM integration for function naming
- **Round-trip validation**: `--validate` framework in deasmiigs

### v2.1.0 (January 5, 2026)

New features added:
- **PHASE/DEPHASE**: Code phasing for relocated code
- **BRAS**: Smart branch pseudo-instruction
- **DC.P2/PSTR2**: 2-byte length Pascal strings
- **Ternary operator**: `cond ? true : false`
- **Underscore separators**: `$1234_5678`
- **17 expression functions**: &DEFINED, &STRLEN, &HIBYTE, etc.

See [CHANGELOG.md](CHANGELOG.md) for full details.

---

## Scope Note

This roadmap contains strategic and historical planning material.
Do not treat the remaining sections as canonical pass/fail status.
Use `docs/STATUS.md` for current state.

---

## Executive Summary

This document outlines a roadmap to extend Rosetta Toolchain from an MPW-compatible cross-assembler into a complete Apple IIGS development toolchain. The recommendations are based on:

1. Comparative analysis with existing tools (Merlin32, cc65, ORCA/M, Calypsi, WDC)
2. Modern development workflow expectations
3. Apple IIGS ecosystem-specific requirements
4. Current Rosetta Toolchain architecture assessment

**Goal**: A useful toolchain for Apple IIGS development, source preservation, and ROM analysis.

---

## Table of Contents

1. [Current State Assessment](#current-state-assessment)
2. [Competitive Landscape](#competitive-landscape)
3. [Tier 1: Critical Features](#tier-1-critical-features)
4. [Tier 2: High-Value Features](#tier-2-high-value-features)
5. [Tier 3: Advanced Features](#tier-3-advanced-features)
6. [Tier 4: Ecosystem Features](#tier-4-ecosystem-features)
7. [Proposed Architecture](#proposed-architecture)
8. [Standard Library Design](#standard-library-design)
9. [Implementation Phases](#implementation-phases)
10. [Success Metrics](#success-metrics)
11. [Appendices](#appendices)

---

## Current State Assessment

### Strengths

| Component | Status | Quality |
|-----------|--------|---------|
| Assembler (asmiigs) | Core features implemented | Modular; 20 expression functions, branch-relaxation |
| Linker (linkiigs) | Core features implemented | OMF v2.1, backed by liblink + lib65816 |
| Decompiler (deasmiigs) | Core features implemented | 51 modules, CIDAR source-recovery pipeline |
| C Compiler (cciigs) | Complete with shared runtime | C89/C99/C11/C23, ~203 e2e tests, sigdb toolbox lowering |
| Pascal Compiler (pciigs) | Complete with shared runtime | ISO 7185 + ORCA-compatible extensions, 201 e2e tests |
| Code Generator (libcg) | Working | P-code IR, 6-pass optimizer, native peephole |
| Shared libraries | Stable | lib65816 (CPU/OMF/sim), libcg, liblink, libdisk |
| MPW Syntax Support | Broad coverage | Common directives implemented |
| OMF v2.1 Output | Working | Multi-segment |
| Documentation | Partial | Gap Analysis section in the private development repository's audit notes |

### Architecture Quality

The toolchain is organized as thin command-line front ends (`apps/`) over shared
libraries (`libs/`), which eliminates code duplication and keeps behavior
consistent across every tool:

```
                    +-------------------------------------------+
                    |                  libs/                    |
                    |  lib65816   libcg    liblink    libdisk   |
                    |  (CPU/OMF/  (p-code  (reloc/    (ProDOS/  |
                    |   sim)      IR->816) archives)  disk img) |
                    +-------------------------------------------+
                                       ^
       +----------+----------+---------+---------+----------+----------+
       |          |          |         |         |          |          |
   asmiigs    linkiigs   deasmiigs   cciigs    pciigs    reziigs   diskiigs
       (+ dumpiigs, fesextract, lspiigs, runiigs, rosetta-cli, romiigs)
```

The 13 CLI tools and 4 libraries build together under one CMake tree with the
full CTest suite green (201/201 serial).

### Gaps Identified (Updated 2026-01-18)

| Gap | Impact | Priority | Status |
|-----|--------|----------|--------|
| ~~No Windows builds~~ | ~~Blocks 50%+ users~~ | ~~Critical~~ | ✅ RESOLVED |
| ~~No pre-built releases~~ | ~~Friction to adoption~~ | ~~Critical~~ | ✅ RESOLVED (GitHub Actions) |
| ~~No resource compiler~~ | ~~Can't build full apps~~ | ~~High~~ | ✅ RESOLVED (reziigs) |
| No IDE integration | Poor developer experience | High | PARTIAL (LSP + VS Code) |
| Full source-level (DAP) debugging | Slower debug cycle | Medium | PARTIAL (symbols + LSP diagnostics ship; DAP/source-level is roadmap) |
| ~~No standard library~~ | ~~Every project reinvents~~ | ~~Medium~~ | ✅ PARTIAL (stdlib/ exists) |
| No package manager | No code sharing | Low | IN PROGRESS (local install) |

---

## Competitive Landscape

### Tool Comparison Matrix

| Feature | Rosetta Toolchain 2.3 | Merlin32 | cc65/ca65 | ORCA/M | Calypsi |
|---------|------------|----------|-----------|--------|---------|
| **Syntax** | MPW/ORCA-M-compatible | Merlin | ca65 | MPW | Custom |
| **Cross-platform** | Yes | Yes | Yes | No | Yes |
| **OMF v2.1** | Yes | No | Partial | Full | Yes |
| **Multi-segment** | Yes | No | Limited | Yes | Yes |
| **Resources** | Yes | No | No | Yes | No |
| **C Compiler** | Yes (cciigs) | No | Yes | Yes | Yes |
| **IDE Support** | Partial (LSP) | No | Yes | No | Yes |
| **Debugging** | Partial (symbols + LSP) | No | Yes | No | Yes |
| **Decompiler** | Yes | No | No | No | No |
| **Active Dev** | Yes | Slow | Yes | No | Yes |
| **Cost** | Free | Free | Free | Free | $200+ |
| **Documentation** | Medium | Good | Excellent | Legacy | Excellent |

### Competitive Positioning

**Rosetta Toolchain's Unique Value Propositions:**

1. **Only cross-platform MPW-compatible assembler** - Essential for historical source
2. **Only toolchain with integrated decompiler** - Round-trip development
3. **Clean modern codebase** - Maintainable, extensible
4. **Free and open source** - No cost barrier

**Key Differentiators to Develop (Remaining):**

1. IDE build/debug integration (tasks + DAP)
2. Debugging support (symbols + DAP workflows)
3. Package registry + ecosystem growth
4. Online playground and onboarding polish

---

## Tier 1: Critical Features

These features are blocking adoption and must be addressed first.

### 1.1 Windows Build System ✅ COMPLETE

**Priority**: Critical
**Effort**: Low (1-2 days)
**Impact**: Unblocks 50%+ of potential users
**Status**: ✅ COMPLETE - Windows builds work with MSVC and MinGW

#### Requirements

- CMake builds work on Windows with MinGW-w64 or MSVC
- All tests pass on Windows
- No Unix-specific code paths

#### Implementation

```cmake
# CMakeLists.txt additions
if(WIN32)
    # Windows-specific settings
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
    if(MSVC)
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} /utf-8")
    endif()
endif()

# Cross-platform path handling
if(CMAKE_HOST_WIN32)
    set(PATH_SEPARATOR "\\")
else()
    set(PATH_SEPARATOR "/")
endif()
```

#### Validation

```bash
# Windows (PowerShell)
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
ctest --test-dir build -C Release

# Windows (MinGW)
cmake -B build -G "MinGW Makefiles"
cmake --build build
ctest --test-dir build
```

### 1.2 Pre-built Release Binaries ✅ COMPLETE

**Priority**: Critical
**Effort**: Low (1 day)
**Impact**: Zero-friction installation
**Status**: ✅ COMPLETE - GitHub Actions workflow in `.github/workflows/release.yml`

#### Release Matrix

| Platform | Architecture | Format |
|----------|--------------|--------|
| Windows | x64 | .zip |
| Windows | x86 | .zip |
| macOS | x64 | .tar.gz |
| macOS | ARM64 | .tar.gz |
| Linux | x64 | .tar.gz |
| Linux | ARM64 | .tar.gz |

#### GitHub Actions Workflow

```yaml
# .github/workflows/release.yml
name: Release

on:
  push:
    tags:
      - 'v*'

jobs:
  build:
    strategy:
      matrix:
        include:
          - os: windows-latest
            arch: x64
            artifact: rosetta-windows-x64
          - os: windows-latest
            arch: x86
            artifact: rosetta-windows-x86
          - os: macos-latest
            arch: x64
            artifact: rosetta-macos-x64
          - os: macos-14
            arch: arm64
            artifact: rosetta-macos-arm64
          - os: ubuntu-latest
            arch: x64
            artifact: rosetta-linux-x64

    runs-on: ${{ matrix.os }}

    steps:
      - uses: actions/checkout@v4

      - name: Configure
        run: cmake -B build -DCMAKE_BUILD_TYPE=Release

      - name: Build
        run: cmake --build build --config Release

      - name: Test
        run: ctest --test-dir build -C Release --output-on-failure

      - name: Package
        run: |
          mkdir -p dist
          cp build/asmiigs/asmiigs* dist/
          cp build/linkiigs/linkiigs* dist/
          cp build/deasmiigs/deasmiigs* dist/
          cp -r include dist/
          cp -r docs dist/
          cp README.md LICENSE dist/

      - name: Upload artifact
        uses: actions/upload-artifact@v4
        with:
          name: ${{ matrix.artifact }}
          path: dist/

  release:
    needs: build
    runs-on: ubuntu-latest
    steps:
      - name: Download artifacts
        uses: actions/download-artifact@v4

      - name: Create release
        uses: softprops/action-gh-release@v1
        with:
          files: |
            rosetta-windows-x64.zip
            rosetta-windows-x86.zip
            rosetta-macos-x64.tar.gz
            rosetta-macos-arm64.tar.gz
            rosetta-linux-x64.tar.gz
```

### 1.3 Resource Compiler (reziigs) ✅ COMPLETE

**Priority**: Critical
**Effort**: High (2-4 weeks)
**Impact**: Enables building complete IIGS applications
**Status**: ✅ COMPLETE - `reziigs/` with lexer, parser, types, and output modules

#### Overview

IIGS applications require resources for UI elements, icons, version info, etc. No cross-platform resource compiler exists. Rosetta Toolchain should fill this gap.

#### Rez Language Subset

Support the essential resource types:

```c
/* Example: application resources */

#include "Types.r"
#include "GSOS.r"

/* Application icon */
resource rIcon (1, "Application Icon", purgeable3) {
    $"F0F0 F0F0 F0F0 F0F0 F0F0 F0F0 F0F0 F0F0"
    $"F000 0000 0000 0000 0000 0000 0000 000F"
    /* ... */
};

/* Menu bar */
resource rMenuBar (1) {
    { 1, 2, 3 };  /* Menu IDs */
};

resource rMenu (1, "Apple") {
    1,              /* Menu ID */
    refIsResource * menuTitleRefShift + refIsResource * itemRefShift,
    1,              /* Title ref */
    { 1, 2 }        /* Item refs */
};

resource rMenuItem (1, "About...") {
    1,              /* Item ID */
    "","",          /* Key equiv */
    0,              /* Check mark */
    refIsResource * itemTitleRefShift,
    1               /* Title ref */
};

resource rPString (1) { "About My Application" };

/* Version resource */
resource rVersion (1) {
    { 1, 0, 0, release, 0 },
    verUS,
    "My Application",
    "Copyright 2025"
};
```

#### Architecture

```
reziigs/
├── include/
│   ├── rez.h           # Public API
│   ├── types.h         # Resource type definitions
│   └── parser.h        # Parser structures
├── src/
│   ├── main.c          # Entry point
│   ├── lexer.c         # Tokenizer
│   ├── parser.c        # Rez grammar parser
│   ├── types/          # Type-specific handlers
│   │   ├── rIcon.c
│   │   ├── rMenu.c
│   │   ├── rWindow.c
│   │   ├── rControl.c
│   │   ├── rString.c
│   │   └── rVersion.c
│   ├── output/
│   │   ├── resource_fork.c   # Resource fork output
│   │   ├── applesingle.c     # AppleSingle container
│   │   └── binary.c          # Raw resource data
│   └── includes/       # Standard include files
│       ├── Types.r
│       ├── GSOS.r
│       ├── Menus.r
│       ├── Windows.r
│       └── Controls.r
└── tests/
```

#### Command Line Interface

```bash
# Compile resources
reziigs -o myapp.res resources.r

# Output to AppleSingle (for cross-platform)
reziigs -o myapp.as -f applesingle resources.r

# Include search paths
reziigs -I ./includes -I /usr/share/rosetta/includes -o myapp.res resources.r

# Decompile resources (derez)
dereziigs -o resources.r myapp.res
```

#### Resource Types to Support (Priority Order)

| Type | Code | Purpose | Priority |
|------|------|---------|----------|
<!-- codes corrected to the Resource Manager's table (ROS-4); see apps/reziigs/include/rez.h -->
| rVersion | $8029 | Version info | High |
| rComment | $802A | Comments | High |
| rPString | $8006 | Pascal strings | High |
| rCString | $801D | C strings | High |
| rIcon | $8001 | Small icons | High |
| rMenu | $8009 | Menus | High |
| rMenuBar | $8008 | Menu bars | High |
| rMenuItem | $800A | Menu items | High |
| rWindParam1 | $800E | Windows | Medium |
| rControlList | $8003 | Controls | Medium |
| rControlTemplate | $8004 | Control templates | Medium |
| rAlertString | $8015 | Alert strings | Medium |
| rToolStartup | $8013 | Tool init | Medium |
| rTextForLETextBox2 | $800B | Text data | Medium |
| rPicture | $8002 | Pictures | Low |
| rCursor | $8027 | Cursors | Low |
| rSoundSample | $8024 | Sound samples | Low |

### 1.4 Emulator Integration

**Priority**: High
**Effort**: Medium (1 week)
**Impact**: Rapid development iteration

#### Supported Emulators

| Emulator | Platform | Integration Method |
|----------|----------|-------------------|
| GSplus | All | Command line + shared memory |
| KEGS | All | Command line |
| MAME (apple2gs) | All | Command line |
| GSport | All | Command line |

#### Integration Features

```bash
# Launch built program in emulator
rosetta run myapp.sys16 --emulator=gsplus

# Launch with debugging enabled
rosetta run myapp.sys16 --emulator=gsplus --debug

# Specify disk image
rosetta run myapp.sys16 --emulator=gsplus --disk=work.2mg

# Auto-create bootable disk
rosetta run myapp.sys16 --emulator=gsplus --auto-disk
```

#### Implementation

```c
/* emulator.h */
typedef struct {
    const char *name;
    const char *executable;
    const char *args_template;
    bool supports_debug;
    bool supports_shared_memory;
} EmulatorConfig;

/* Default configurations */
static const EmulatorConfig EMULATORS[] = {
    {
        .name = "gsplus",
        .executable = "GSplus",
        .args_template = "-config %s",
        .supports_debug = true,
        .supports_shared_memory = true
    },
    {
        .name = "kegs",
        .executable = "kegs",
        .args_template = "",
        .supports_debug = false,
        .supports_shared_memory = false
    },
    {
        .name = "mame",
        .executable = "mame",
        .args_template = "apple2gs -flop1 %s",
        .supports_debug = true,
        .supports_shared_memory = false
    }
};
```

#### Disk Image Creation

For seamless testing, Rosetta Toolchain should create bootable disk images:

```c
/* disk.h */

/* Create a ProDOS disk image with the built executable */
int create_prodos_image(const char *output_path,
                        const char *volume_name,
                        const char *executable_path,
                        const char *resource_path);

/* Supported formats */
typedef enum {
    DISK_FORMAT_2MG,      /* 2IMG format */
    DISK_FORMAT_PO,       /* ProDOS order */
    DISK_FORMAT_HDV,      /* Hard disk image */
    DISK_FORMAT_DC42      /* DiskCopy 4.2 */
} DiskFormat;
```

---

## Tier 2: High-Value Features

These features significantly improve developer experience.

### 2.1 VS Code Extension

**Priority**: High
**Effort**: Medium (1-2 weeks)
**Impact**: Modern IDE experience for majority of developers

#### Extension Features

| Feature | Description |
|---------|-------------|
| Syntax Highlighting | MPW/ORCA-M-compatible assembly syntax |
| Snippets | Common patterns, macros |
| Build Task | Integrated build with problem matcher |
| Error Navigation | Click errors to jump to source |
| Outline View | Labels, procedures, macros |
| Hover Documentation | Opcode reference, macro expansion |
| Go to Definition | Labels, equates, macros |
| Find References | Where is symbol used |
| Code Folding | PROC/ENDP, conditionals |

#### Package Structure

```
tools/vscode-rosetta/
├── package.json
├── tsconfig.json
├── src/
│   ├── extension.ts        # Main entry
│   ├── providers/
│   │   ├── completion.ts   # Autocomplete
│   │   ├── definition.ts   # Go to definition
│   │   ├── hover.ts        # Hover info
│   │   ├── symbols.ts      # Document symbols
│   │   └── diagnostics.ts  # Error reporting
│   ├── parsers/
│   │   ├── lexer.ts        # Tokenizer
│   │   └── parser.ts       # Simple parser
│   └── data/
│       ├── opcodes.json    # 65816 opcodes
│       └── directives.json # MPW directives
├── syntaxes/
│   └── mpw-asm.tmLanguage.json
├── snippets/
│   └── mpw-asm.json
└── language-configuration.json
```

#### Syntax Highlighting Grammar

```json
{
  "name": "MPW 65816 Assembly",
  "scopeName": "source.asm.mpw",
  "patterns": [
    { "include": "#comments" },
    { "include": "#strings" },
    { "include": "#numbers" },
    { "include": "#labels" },
    { "include": "#opcodes" },
    { "include": "#directives" },
    { "include": "#macros" }
  ],
  "repository": {
    "comments": {
      "patterns": [
        {
          "match": ";.*$",
          "name": "comment.line.semicolon.mpw"
        },
        {
          "match": "\\*.*$",
          "name": "comment.line.asterisk.mpw"
        }
      ]
    },
    "labels": {
      "patterns": [
        {
          "match": "^([A-Za-z_~][A-Za-z0-9_]*)\\s*(?=:?\\s*(?:equ|EQU|PROC|proc))",
          "captures": {
            "1": { "name": "entity.name.function.mpw" }
          }
        },
        {
          "match": "^(@[A-Za-z_][A-Za-z0-9_]*)",
          "name": "entity.name.label.local.mpw"
        }
      ]
    },
    "opcodes": {
      "match": "\\b(ADC|AND|ASL|BCC|BCS|BEQ|BIT|BMI|BNE|BPL|BRA|BRK|BRL|BVC|BVS|CLC|CLD|CLI|CLV|CMP|COP|CPX|CPY|DEC|DEX|DEY|EOR|INC|INX|INY|JML|JMP|JSL|JSR|LDA|LDX|LDY|LSR|MVN|MVP|NOP|ORA|PEA|PEI|PER|PHA|PHB|PHD|PHK|PHP|PHX|PHY|PLA|PLB|PLD|PLP|PLX|PLY|REP|ROL|ROR|RTI|RTL|RTS|SBC|SEC|SED|SEI|SEP|STA|STP|STX|STY|STZ|TAX|TAY|TCD|TCS|TDC|TRB|TSB|TSC|TSX|TXA|TXS|TXY|TYA|TYX|WAI|WDM|XBA|XCE|adc|and|asl|bcc|bcs|beq|bit|bmi|bne|bpl|bra|brk|brl|bvc|bvs|clc|cld|cli|clv|cmp|cop|cpx|cpy|dec|dex|dey|eor|inc|inx|iny|jml|jmp|jsl|jsr|lda|ldx|ldy|lsr|mvn|mvp|nop|ora|pea|pei|per|pha|phb|phd|phk|php|phx|phy|pla|plb|pld|plp|plx|ply|rep|rol|ror|rti|rtl|rts|sbc|sec|sed|sei|sep|sta|stp|stx|sty|stz|tax|tay|tcd|tcs|tdc|trb|tsb|tsc|tsx|txa|txs|txy|tya|tyx|wai|wdm|xba|xce)\\b",
      "name": "keyword.mnemonic.mpw"
    },
    "directives": {
      "match": "\\b(INCLUDE|PROC|ENDP|ENTRY|EXPORT|IMPORT|EQU|equ|DC|DS|ORG|LONGA|LONGI|longa|longi|MACHINE|SEGMENT|ENDSEG|IF|ELSE|ENDIF|MACRO|ENDM|RECORD|ENDR)\\b",
      "name": "keyword.directive.mpw"
    },
    "numbers": {
      "patterns": [
        {
          "match": "\\$[0-9A-Fa-f]+",
          "name": "constant.numeric.hex.mpw"
        },
        {
          "match": "%[01]+",
          "name": "constant.numeric.binary.mpw"
        },
        {
          "match": "@[0-7]+",
          "name": "constant.numeric.octal.mpw"
        },
        {
          "match": "\\b[0-9]+\\b",
          "name": "constant.numeric.decimal.mpw"
        }
      ]
    },
    "strings": {
      "patterns": [
        {
          "begin": "'",
          "end": "'",
          "name": "string.quoted.single.mpw"
        },
        {
          "begin": "\"",
          "end": "\"",
          "name": "string.quoted.double.mpw"
        }
      ]
    }
  }
}
```

#### Build Task Definition

```json
{
  "version": "2.0.0",
  "tasks": [
    {
      "label": "Rosetta: Build",
      "type": "shell",
      "command": "asmiigs",
      "args": [
        "-l",
        "-o", "${fileBasenameNoExtension}.o",
        "${file}"
      ],
      "problemMatcher": {
        "owner": "rosetta",
        "fileLocation": ["relative", "${workspaceFolder}"],
        "pattern": {
          "regexp": "^(.+):(\\d+):\\s+(Error|Warning):\\s+(.+)$",
          "file": 1,
          "line": 2,
          "severity": 3,
          "message": 4
        }
      },
      "group": {
        "kind": "build",
        "isDefault": true
      }
    }
  ]
}
```

### 2.2 Source-Level Debugging

**Priority**: High
**Effort**: High (3-4 weeks)
**Impact**: Dramatically faster debugging

#### Debug Information Format

Design a debug symbol format compatible with potential emulator integration:

```
; ROSETTA DEBUG FORMAT v1.0

.debug_info
  producer "Rosetta v2.1.0"
  language MPW_ASM
  comp_dir "/path/to/myproject"

.debug_files
  file 0 "main.asm" mtime 1703696400 size 4523
  file 1 "macros.asm" mtime 1703696300 size 1200
  file 2 "data.asm" mtime 1703696200 size 800

.debug_lines
  ; segment 0 (CODE)
  segment 0
  addr $002000 file 0 line 45 column 1 stmt
  addr $002003 file 0 line 46 column 1 stmt
  addr $002007 file 0 line 47 column 1 stmt
  addr $00200A file 0 line 50 column 1 stmt prologue_end
  addr $002015 file 0 line 55 column 1 stmt
  ; ... continued

.debug_symbols
  ; Functions/procedures
  symbol "Main" type PROC addr $002000 size 150 file 0 line 45
  symbol "DrawScreen" type PROC addr $002096 size 85 file 0 line 100
  symbol "HandleEvent" type PROC addr $0020EB size 120 file 0 line 150

  ; Global variables
  symbol "ScreenPtr" type WORD addr $0000E0 file 1 line 10
  symbol "EventRec" type RECORD addr $0000E2 size 16 file 1 line 12
  symbol "Counter" type LONG addr $0000F2 file 1 line 15

  ; Constants/equates
  symbol "SCREEN_WIDTH" type CONST value $0140 file 2 line 5
  symbol "SCREEN_HEIGHT" type CONST value $00C8 file 2 line 6

.debug_scopes
  scope "Main" parent GLOBAL low $002000 high $002096
  scope "Main.loop" parent "Main" low $00200A high $002050
  scope "DrawScreen" parent GLOBAL low $002096 high $0020EB
```

#### Assembler Integration

```bash
# Generate debug info
asmiigs -g -o myapp.o main.asm

# Debug info in separate file
asmiigs -g --debug-file=myapp.dbg -o myapp.o main.asm

# Include in OMF (custom segment)
asmiigs -g --embed-debug -o myapp.o main.asm
```

#### Debug Adapter Protocol (DAP)

For VS Code debugging, implement DAP:

```typescript
// rosetta-debug/src/debugAdapter.ts

class RosettaDebugSession extends LoggingDebugSession {
    private emulator: EmulatorConnection;
    private debugInfo: DebugInfo;
    private breakpoints: Map<string, Breakpoint[]>;

    protected initializeRequest(response: DebugProtocol.InitializeResponse) {
        response.body = {
            supportsConfigurationDoneRequest: true,
            supportsFunctionBreakpoints: true,
            supportsConditionalBreakpoints: true,
            supportsStepBack: false,  // Emulator dependent
            supportsSetVariable: true,
            supportsRestartRequest: true,
            supportsModulesRequest: true,
            supportsReadMemoryRequest: true,
            supportsWriteMemoryRequest: true,
            supportsDisassembleRequest: true
        };
        this.sendResponse(response);
    }

    protected async setBreakPointsRequest(
        response: DebugProtocol.SetBreakpointsResponse,
        args: DebugProtocol.SetBreakpointsArguments
    ) {
        const source = args.source.path;
        const breakpoints: Breakpoint[] = [];

        for (const bp of args.breakpoints || []) {
            const addr = this.debugInfo.getAddressForLine(source, bp.line);
            if (addr !== undefined) {
                await this.emulator.setBreakpoint(addr);
                breakpoints.push({
                    verified: true,
                    line: bp.line,
                    source: args.source
                });
            }
        }

        response.body = { breakpoints };
        this.sendResponse(response);
    }

    protected async stackTraceRequest(
        response: DebugProtocol.StackTraceResponse
    ) {
        const frames: StackFrame[] = [];
        const regs = await this.emulator.getRegisters();

        // Current location
        const currentSym = this.debugInfo.getSymbolForAddress(regs.PC);
        const currentLoc = this.debugInfo.getLocationForAddress(regs.PC);

        frames.push({
            id: 0,
            name: currentSym?.name || `$${regs.PC.toString(16)}`,
            source: currentLoc ? { path: currentLoc.file } : undefined,
            line: currentLoc?.line || 0,
            column: 1
        });

        // Walk stack for JSR/JSL return addresses
        // (Implementation depends on emulator capability)

        response.body = { stackFrames: frames, totalFrames: frames.length };
        this.sendResponse(response);
    }
}
```

### 2.3 Incremental Builds

**Priority**: Medium
**Effort**: Medium (1 week)
**Impact**: Faster iteration for large projects

#### Dependency Tracking

```c
/* deps.h */

typedef struct {
    char *source_file;
    time_t source_mtime;
    char *object_file;
    time_t object_mtime;
    char **includes;
    int include_count;
    uint32_t source_hash;
} FileDependency;

typedef struct {
    FileDependency *files;
    int file_count;
    char *deps_file;  /* .deps cache */
} DependencyGraph;

/* Check if rebuild needed */
bool needs_rebuild(DependencyGraph *graph, const char *source);

/* Update dependency info after successful build */
void update_dependency(DependencyGraph *graph, const char *source,
                       const char **includes, int include_count);
```

#### Dependency File Format

```makefile
# .rosetta.deps - Auto-generated dependency cache
main.o: main.asm \
    macros.asm \
    equates.asm \
    toolbox.macros.asm
    @mtime 1703696400
    @hash 0xABCD1234

screen.o: screen.asm \
    macros.asm \
    equates.asm
    @mtime 1703696350
    @hash 0xDEF56789
```

#### Make Integration

```makefile
# Auto-generate dependencies
%.d: %.asm
	$(ASMIIGS) -M -MF $@ $<

-include $(SOURCES:.asm=.d)
```

### 2.4 Standard Macro Library ✅ PARTIAL

**Priority**: Medium
**Effort**: Low (3-5 days)
**Impact**: Batteries included experience
**Status**: ✅ PARTIAL - `stdlib/` ships ~174 `*.macros.asm` files (83,000+ lines) across toolbox (17), gsos (5), prodos (1), math (6), string (3), debug (4), and primitives (13), plus the app (1), game (104), graphics (10), hardware (4), and util (5) libraries (the structure diagram below is illustrative, not exhaustive)

#### Library Structure

```
stdlib/
├── toolbox/
│   ├── quickdraw.macros.asm    # QD tool calls
│   ├── events.macros.asm       # Event manager
│   ├── windows.macros.asm      # Window manager
│   ├── menus.macros.asm        # Menu manager
│   ├── controls.macros.asm     # Control manager
│   ├── dialogs.macros.asm      # Dialog manager
│   ├── memory.macros.asm       # Memory manager
│   ├── sound.macros.asm        # Sound tools
│   ├── text.macros.asm         # TextEdit
│   ├── lists.macros.asm        # List manager
│   ├── scrap.macros.asm        # Scrap manager
│   ├── fonts.macros.asm        # Font manager
│   └── all.macros.asm          # Include all
├── gsos/
│   ├── files.macros.asm        # File operations
│   ├── devices.macros.asm      # Device calls
│   ├── memory.macros.asm       # GS/OS memory
│   └── all.macros.asm
├── prodos/
│   ├── mli.macros.asm          # ProDOS MLI calls
│   └── files.macros.asm        # File operations
├── math/
│   ├── fixed.macros.asm        # 16.16 fixed point
│   ├── trig.macros.asm         # Sin/cos tables
│   ├── mul16.macros.asm        # 16x16 multiply
│   └── div16.macros.asm        # 16/16 divide
├── string/
│   ├── pascal.macros.asm       # Pascal strings
│   ├── cstring.macros.asm      # C strings
│   ├── convert.macros.asm      # Number to string
│   └── compare.macros.asm      # String compare
├── data/
│   ├── tables.macros.asm       # Table macros
│   ├── compress.macros.asm     # LZ4/PackBits
│   └── checksum.macros.asm     # CRC16/32
├── debug/
│   ├── trace.macros.asm        # Debug tracing
│   ├── assert.macros.asm       # Assertions
│   └── profile.macros.asm      # Profiling
└── rosetta.macros.asm          # Master include
```

#### Example: Toolbox Macros

```asm
;-----------------------------------------------------------
; quickdraw.macros.asm - QuickDraw II Tool Macros
;-----------------------------------------------------------

; Tool number
QDTools         equ $04

; Initialize QuickDraw
; Usage: _QDStartUp <dPageAddr>,<masterSCB>,<maxWidth>,<userID>
        MACRO
&lab    _QDStartUp &dpage,&scb,&width,&userid
&lab    pea &userid
        pea &width
        pea &scb
        pea &dpage
        ldx #$0204              ; StartUp
        jsl $E10000
        MEND

; Shutdown QuickDraw
        MACRO
&lab    _QDShutDown
&lab    ldx #$0304              ; ShutDown
        jsl $E10000
        MEND

; SetPenSize
; Usage: _SetPenSize <width>,<height>
        MACRO
&lab    _SetPenSize &w,&h
&lab    pea &h
        pea &w
        ldx #$3A04
        jsl $E10000
        MEND

; MoveTo
; Usage: _MoveTo <x>,<y>
        MACRO
&lab    _MoveTo &x,&y
&lab    pea &y
        pea &x
        ldx #$3B04
        jsl $E10000
        MEND

; LineTo
; Usage: _LineTo <x>,<y>
        MACRO
&lab    _LineTo &x,&y
&lab    pea &y
        pea &x
        ldx #$3C04
        jsl $E10000
        MEND

; SetSolidPenPat
; Usage: _SetSolidPenPat <color>
        MACRO
&lab    _SetSolidPenPat &color
&lab    pea &color
        ldx #$3704
        jsl $E10000
        MEND

; DrawString - Draw Pascal string at current pen location
; Usage: _DrawString <stringAddr>
        MACRO
&lab    _DrawString &str
&lab    pea ^&str
        pea &str
        ldx #$A504
        jsl $E10000
        MEND
```

#### Example: Fixed-Point Math

```asm
;-----------------------------------------------------------
; fixed.macros.asm - 16.16 Fixed Point Math
;-----------------------------------------------------------

; Fixed point constants
FP_ZERO         equ $00000000       ; 0.0
FP_ONE          equ $00010000       ; 1.0
FP_HALF         equ $00008000       ; 0.5
FP_NEG_ONE      equ $FFFF0000       ; -1.0
FP_PI           equ $0003243F       ; 3.14159...
FP_2PI          equ $0006487E       ; 6.28318...

; Convert integer to fixed point (A = integer, result in A:X)
        MACRO
&lab    _IntToFixed
&lab    ldx #0                  ; Low word = 0
        xba                     ; Integer to high byte
        and #$FF00
        MEND

; Fixed point multiply: (A:X) * (Y:stack) -> A:X
; Uses direct page for temp storage
        MACRO
&lab    _FixedMul &multiplier
&lab    pha                     ; Save high word
        phx                     ; Save low word
        ; ... (full implementation)
        MEND

; Fixed point divide: (A:X) / (Y:stack) -> A:X
        MACRO
&lab    _FixedDiv &divisor
&lab    ; ... implementation
        MEND

; Macro to define fixed point constant from float
; Usage: FP 3.14159
        MACRO
&lab    FP &value
&lab    DC.L (&value)*65536
        MEND
```

---

## Tier 3: Advanced Features

These features would further enhance Rosetta Toolchain's capabilities.

### 3.1 Language Server Protocol (LSP)

**Priority**: Medium
**Effort**: High (3-4 weeks)
**Impact**: IDE-agnostic intelligence

#### Benefits Over VS Code Extension Alone

- Works in any LSP-compatible editor (Neovim, Emacs, Sublime, etc.)
- Richer semantic analysis
- Real-time error checking
- Refactoring support

#### Architecture

```
lspiigs/
├── src/
│   ├── main.c              # Server entry point
│   ├── protocol/
│   │   ├── jsonrpc.c       # JSON-RPC 2.0
│   │   ├── messages.c      # LSP message types
│   │   └── transport.c     # stdio/socket
│   ├── analysis/
│   │   ├── workspace.c     # Multi-file analysis
│   │   ├── symbols.c       # Symbol database
│   │   ├── references.c    # Find references
│   │   └── diagnostics.c   # Error reporting
│   └── handlers/
│       ├── initialize.c
│       ├── completion.c
│       ├── definition.c
│       ├── hover.c
│       ├── references.c
│       ├── rename.c
│       └── formatting.c
└── lib/
    └── cJSON/              # JSON parsing
```

#### Capabilities

```json
{
  "capabilities": {
    "textDocumentSync": {
      "openClose": true,
      "change": 2,
      "save": { "includeText": true }
    },
    "completionProvider": {
      "triggerCharacters": [".", "#", "$", "@", "_"],
      "resolveProvider": true
    },
    "hoverProvider": true,
    "definitionProvider": true,
    "referencesProvider": true,
    "documentSymbolProvider": true,
    "workspaceSymbolProvider": true,
    "renameProvider": {
      "prepareProvider": true
    },
    "documentFormattingProvider": true,
    "foldingRangeProvider": true,
    "diagnosticProvider": {
      "interFileDependencies": true,
      "workspaceDiagnostics": true
    }
  }
}
```

### 3.2 Unit Test Framework

**Priority**: Medium
**Effort**: Medium (1-2 weeks)
**Impact**: Quality assurance for 65816 code

#### Test Syntax

```asm
;-----------------------------------------------------------
; tests/test_math.asm - Unit tests for math routines
;-----------------------------------------------------------

        INCLUDE 'testiigs.asm'
        INCLUDE 'math.macros.asm'

;-----------------------------------------------------------
        TEST_SUITE 'Math Operations'
;-----------------------------------------------------------

        TEST 'Add16 basic addition'
        lda #$0005
        sta >Operand1
        lda #$0003
        sta >Operand2
        jsr Add16
        EXPECT_A $0008
        ENDTEST

        TEST 'Add16 with carry'
        lda #$FFFE
        sta >Operand1
        lda #$0005
        sta >Operand2
        jsr Add16
        EXPECT_A $0003
        EXPECT_CARRY_SET
        ENDTEST

        TEST 'Mul16 multiply'
        lda #$0010
        sta >Operand1
        lda #$0010
        sta >Operand2
        jsr Mul16
        EXPECT_A $0100
        ENDTEST

        TEST 'Mul16 overflow handled'
        lda #$FFFF
        sta >Operand1
        sta >Operand2
        jsr Mul16
        EXPECT_OVERFLOW_SET
        ENDTEST

        TEST 'Div16 divide'
        lda #$0064          ; 100
        sta >Operand1
        lda #$000A          ; 10
        sta >Operand2
        jsr Div16
        EXPECT_A $000A      ; 10
        EXPECT_X $0000      ; remainder 0
        ENDTEST

        TEST 'Div16 with remainder'
        lda #$000B          ; 11
        sta >Operand1
        lda #$0003          ; 3
        sta >Operand2
        jsr Div16
        EXPECT_A $0003      ; 3
        EXPECT_X $0002      ; remainder 2
        ENDTEST

        TEST 'Div16 by zero returns error'
        lda #$0064
        sta >Operand1
        stz >Operand2       ; Zero
        jsr Div16
        EXPECT_CARRY_SET    ; Error flag
        ENDTEST

        END_TEST_SUITE

;-----------------------------------------------------------
; Test Framework Macros
;-----------------------------------------------------------

        MACRO
&lab    TEST &name
&lab    ; Save test name for reporting
        jsr __test_begin
        DC.B &name,0
        MEND

        MACRO
&lab    ENDTEST
&lab    jsr __test_pass
        bra __test_&SESSION
__test_&SYSNDX
        MEND

        MACRO
&lab    EXPECT_A &value
&lab    cmp #&value
        beq *+5
        jsr __test_fail_a
        MEND

        MACRO
&lab    EXPECT_X &value
&lab    cpx #&value
        beq *+5
        jsr __test_fail_x
        MEND

        MACRO
&lab    EXPECT_Y &value
&lab    cpy #&value
        beq *+5
        jsr __test_fail_y
        MEND

        MACRO
&lab    EXPECT_CARRY_SET
&lab    bcs *+5
        jsr __test_fail_carry
        MEND

        MACRO
&lab    EXPECT_CARRY_CLEAR
&lab    bcc *+5
        jsr __test_fail_carry
        MEND

        MACRO
&lab    EXPECT_MEM &addr,&value
&lab    lda >&addr
        cmp #&value
        beq *+5
        jsr __test_fail_mem
        MEND
```

#### Test Runner

```bash
# Run all tests
testiigs tests/*.asm

# Run with emulator backend
testiigs tests/*.asm --backend=gsplus

# Run with CPU emulator (faster, no IIGS features)
testiigs tests/*.asm --backend=lib65816

# Verbose output
testiigs tests/*.asm -v

# Generate JUnit XML (for CI)
testiigs tests/*.asm --output=junit --report=test-results.xml

# Code coverage (requires special build)
testiigs tests/*.asm --coverage --report=coverage.html
```

#### Output

```
testiigs v1.0.0 - Apple IIgs Unit Test Framework

Running test suite: Math Operations
  ✓ Add16 basic addition
  ✓ Add16 with carry
  ✓ Mul16 multiply
  ✓ Mul16 overflow handled
  ✓ Div16 divide
  ✓ Div16 with remainder
  ✓ Div16 by zero returns error

Running test suite: String Operations
  ✓ StrLen empty string
  ✓ StrLen normal string
  ✓ StrCmp equal strings
  ✓ StrCmp different strings
  ✗ StrCpy buffer overflow
    Expected: A = $0000
    Actual:   A = $FFFF
    Location: tests/test_string.asm:45

━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━
Test Results: 11 passed, 1 failed
Time: 0.234s
━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━
```

### 3.3 Peephole Optimizer

**Priority**: Low
**Effort**: Medium (2 weeks)
**Impact**: Smaller, faster code

#### Optimization Patterns

```c
/* optimizer.c */

typedef struct {
    const char *name;
    const uint8_t *pattern;
    int pattern_len;
    const uint8_t *replacement;
    int replacement_len;
    int cycles_saved;
    int bytes_saved;
} PeepholePattern;

static const PeepholePattern PATTERNS[] = {
    /* LDA #0 → LDA #0 can use STZ if available */
    {
        .name = "lda_0_sta_to_stz",
        .pattern = (uint8_t[]){ 0xA9, 0x00, 0x00, 0x8D }, /* LDA #0; STA abs */
        .pattern_len = 4,
        .replacement = (uint8_t[]){ 0x9C }, /* STZ abs */
        .replacement_len = 1,
        .cycles_saved = 2,
        .bytes_saved = 2
    },

    /* PHA; PLA → nothing (dead store) */
    {
        .name = "pha_pla_elimination",
        .pattern = (uint8_t[]){ 0x48, 0x68 },
        .pattern_len = 2,
        .replacement = NULL,
        .replacement_len = 0,
        .cycles_saved = 7,
        .bytes_saved = 2
    },

    /* TAX; TXA → nothing */
    {
        .name = "tax_txa_elimination",
        .pattern = (uint8_t[]){ 0xAA, 0x8A },
        .pattern_len = 2,
        .replacement = NULL,
        .replacement_len = 0,
        .cycles_saved = 4,
        .bytes_saved = 2
    },

    /* CLC; ADC #1 → INC A (65816 only) */
    {
        .name = "clc_adc_1_to_inc",
        .pattern = (uint8_t[]){ 0x18, 0x69, 0x01, 0x00 },
        .pattern_len = 4,
        .replacement = (uint8_t[]){ 0x1A },
        .replacement_len = 1,
        .cycles_saved = 3,
        .bytes_saved = 3
    },

    /* LDA abs; CMP #0; BEQ → LDA abs; BEQ (sets Z flag) */
    {
        .name = "lda_cmp_0_beq",
        .pattern = (uint8_t[]){ 0xAD, 0x00, 0x00, 0xC9, 0x00, 0x00, 0xF0 },
        .pattern_len = 7,
        .replacement = (uint8_t[]){ 0xAD, 0x00, 0x00, 0xF0 },
        .replacement_len = 4,
        .cycles_saved = 3,
        .bytes_saved = 3
    },

    /* ... many more patterns */
};
```

#### Usage

```bash
# Enable optimizer
asmiigs -O main.asm -o main.o

# Optimizer levels
asmiigs -O0 main.asm    # No optimization
asmiigs -O1 main.asm    # Safe optimizations only
asmiigs -O2 main.asm    # All optimizations
asmiigs -Os main.asm    # Optimize for size

# Report optimizations applied
asmiigs -O2 --opt-report main.asm
```

### 3.4 Additional Output Formats

**Priority**: Low
**Effort**: Low (3-5 days)
**Impact**: ROM burning, other use cases

#### Supported Formats

| Format | Extension | Use Case |
|--------|-----------|----------|
| OMF v2.1 | .omf | Standard IIGS executable |
| Raw Binary | .bin | Direct memory image |
| Intel HEX | .hex | EPROM programmers |
| Motorola S-Record | .s19 | EPROM programmers |
| AppleSingle | .as | Cross-platform container |
| ProDOS Binary | .sys | ProDOS 8 executable |

#### Command Line

```bash
# Default OMF output
linkiigs -o myapp.omf main.o

# Raw binary with load address
linkiigs -o myapp.bin -f binary --load-addr=$2000 main.o

# Intel HEX for EPROM
linkiigs -o myapp.hex -f ihex main.o

# AppleSingle (includes resource fork)
linkiigs -o myapp.as -f applesingle --resources=myapp.res main.o

# ProDOS 8 SYS file
linkiigs -o myapp.sys -f prodos-sys --start-addr=$2000 main.o
```

---

## Tier 4: Ecosystem Features

These features build community and long-term sustainability.

### 4.1 Package Manager

**Priority**: Low
**Effort**: High (4-6 weeks)
**Impact**: Code sharing, ecosystem growth

#### Package Format

```yaml
# rosetta.yaml - Package manifest
name: graphics-macros
version: 2.4.1
description: Example graphics helper macros for Apple IIgs
author: Example Author
license: MIT
repository: https://github.com/example/graphics-macros

# Dependencies
dependencies:
  toolbox-macros: "^2.0"
  fixed-point-math: "^1.5"

# What this package provides
exports:
  macros:
    - graphics.equates.asm
    - graphics.macros.asm
    - graphics.tools.asm

# Build-time dependencies
dev-dependencies:
  testiigs: "^1.0"

# Keywords for search
keywords:
  - opengl
  - graphics
  - gpu
  - macros
```

#### Registry

```bash
# Search packages
rosetta search graphics

# Install package
rosetta install graphics-macros

# Install specific version
rosetta install graphics-macros@2.4.1

# Update packages
rosetta update

# Publish package
rosetta publish
```

#### Package Directory Structure

```
~/.rosetta/
├── packages/
│   ├── graphics-macros/
│   │   └── 2.4.1/
│   │       ├── rosetta.yaml
│   │       ├── graphics.equates.asm
│   │       ├── graphics.macros.asm
│   │       └── graphics.tools.asm
│   └── toolbox-macros/
│       └── 2.0.3/
│           └── ...
├── cache/
│   └── registry.json
└── config.yaml
```

### 4.2 Project Templates

**Priority**: Low
**Effort**: Low (2-3 days)
**Impact**: Quick start for new projects

#### Available Templates

```bash
# List templates
rosetta new --list

Available templates:
  nda         - New Desk Accessory
  cda         - Classic Desk Accessory
  cdev        - Control Panel Device
  init        - INIT/INDEV
  tool        - Custom Toolset
  sys16       - System 16 application
  prodos8     - ProDOS 8 application
  game        - Game template (full screen)
  driver      - GS/OS Driver
  fst         - File System Translator
```

#### Template Usage

```bash
# Create new NDA project
rosetta new nda my-utility

# Create with options
rosetta new sys16 my-app --with-resources --with-tests

# Initialize in current directory
rosetta init game
```

#### Template Structure (NDA Example)

```
templates/nda/
├── template.yaml           # Template metadata
├── src/
│   ├── main.asm.template   # Main source (with variables)
│   └── resources.r.template
├── include/
│   └── nda.equates.asm
├── Makefile.template
└── README.md.template
```

```yaml
# template.yaml
name: nda
description: New Desk Accessory template
version: 1.0.0

variables:
  - name: project_name
    prompt: "Project name"
    default: "MyNDA"
  - name: author
    prompt: "Author name"
  - name: menu_title
    prompt: "NDA menu title"
    default: "My Utility"
  - name: window_title
    prompt: "Window title"
    default: "{{menu_title}}"

files:
  - src: src/main.asm.template
    dest: src/{{project_name}}.asm
  - src: src/resources.r.template
    dest: res/{{project_name}}.r
  - src: Makefile.template
    dest: Makefile
  - src: README.md.template
    dest: README.md
```

### 4.3 CI/CD Integration

**Priority**: Low
**Effort**: Low (1-2 days)
**Impact**: Professional project support

#### GitHub Actions Workflow

```yaml
# .github/workflows/iigs-build.yml
name: Apple IIgs Build

on: [push, pull_request]

jobs:
  build:
    runs-on: ubuntu-latest

    steps:
      - uses: actions/checkout@v4

      - name: Install Rosetta
        run: |
          curl -L https://github.com/BradHawthorne/rosetta/releases/latest/download/rosetta-linux-x64.tar.gz | tar xz
          echo "$PWD/rosetta/bin" >> $GITHUB_PATH

      - name: Build
        run: make all

      - name: Run Tests
        run: testiigs tests/*.asm --output=junit --report=test-results.xml

      - name: Upload Test Results
        uses: actions/upload-artifact@v4
        with:
          name: test-results
          path: test-results.xml

      - name: Upload Artifacts
        uses: actions/upload-artifact@v4
        with:
          name: iigs-binaries
          path: |
            *.omf
            *.sys16
```

### 4.4 Online Playground

**Priority**: Low
**Effort**: High (4-6 weeks)
**Impact**: Zero-friction trial, education

#### Features

- Browser-based editor with syntax highlighting
- Assemble and link in browser (WASM build of Rosetta Toolchain)
- Run in JavaScript IIGS emulator
- Share code via URL
- Example library

#### Technology Stack

```
Frontend:
  - Monaco Editor (VS Code's editor)
  - React or Svelte
  - WASM build of Rosetta tools
  - JSIIGS or similar JS emulator

Backend (minimal):
  - Static hosting (GitHub Pages, Cloudflare Pages)
  - Optional: Save/share service
```

---

## Proposed Architecture

> **Note (current layout):** the tree is now organized as `apps/` (the 13
> command-line front ends) over `libs/` (`lib65816`, `libcg`, `liblink`,
> `libdisk`), alongside `stdlib/`, `interfaces/owned/`, `templates/`, `tools/`,
> `data/`, and `docs/`. `testiigs` and `pkgiigs` ship as `rosetta` sub-commands
> rather than standalone executables. The historical target layout below is
> retained for reference.

### Target Directory Structure (historical proposal)

```
rosetta/
├── CMakeLists.txt              # Root build file
├── README.md
├── LICENSE
├── ROADMAP.md                  # This document
│
├── lib65816/                   # Shared library (EXISTING)
│   ├── CMakeLists.txt
│   ├── include/
│   │   ├── lib65816.h
│   │   ├── opcodes.h
│   │   ├── omf.h
│   │   ├── symbols.h
│   │   └── util.h
│   └── src/
│       ├── opcodes.c
│       ├── omf.c
│       ├── symbols.c
│       ├── util.c
│       └── cpu_state.c
│
├── asmiigs/                    # Assembler (EXISTING)
│   ├── CMakeLists.txt
│   ├── include/
│   └── src/
│
├── linkiigs/                   # Linker (EXISTING)
│   ├── CMakeLists.txt
│   ├── include/
│   └── src/
│
├── deasmiigs/                  # Decompiler (EXISTING)
│   ├── CMakeLists.txt
│   ├── include/
│   └── src/
│
├── reziigs/                    # NEW: Resource compiler
│   ├── CMakeLists.txt
│   ├── include/
│   │   ├── rez.h
│   │   ├── parser.h
│   │   └── types.h
│   ├── src/
│   │   ├── main.c
│   │   ├── lexer.c
│   │   ├── parser.c
│   │   ├── types/
│   │   └── output/
│   ├── includes/               # Standard Rez includes
│   │   ├── Types.r
│   │   ├── GSOS.r
│   │   ├── Menus.r
│   │   └── ...
│   └── tests/
│
├── lspiigs/                    # NEW: Language server
│   ├── CMakeLists.txt
│   ├── include/
│   └── src/
│
├── testiigs/                   # NEW: Test framework
│   ├── CMakeLists.txt
│   ├── include/
│   │   └── testiigs.h
│   ├── src/
│   │   ├── main.c
│   │   ├── runner.c
│   │   └── reporter.c
│   └── runtime/
│       └── test_runtime.asm    # Test harness for IIGS
│
├── rosetta-debug/              # NEW: Debug adapter
│   ├── CMakeLists.txt
│   └── src/
│
├── tools/vscode-rosetta/       # VS Code extension
│   ├── package.json
│   ├── tsconfig.json
│   ├── src/
│   ├── syntaxes/
│   └── snippets/
│
├── stdlib/                     # NEW: Standard macro library
│   ├── toolbox/
│   ├── gsos/
│   ├── prodos/
│   ├── math/
│   ├── string/
│   ├── data/
│   ├── debug/
│   └── rosetta.macros.asm
│
├── templates/                  # NEW: Project templates
│   ├── nda/
│   ├── cda/
│   ├── sys16/
│   ├── tool/
│   └── game/
│
├── docs/                       # Enhanced documentation
│   ├── api/
│   │   └── lib65816.md
│   ├── getting-started/
│   │   ├── installation.md
│   │   ├── first-project.md
│   │   └── building.md
│   ├── migration/
│   │   ├── from-merlin.md
│   │   ├── from-orca.md
│   │   └── from-ca65.md
│   ├── reference/
│   │   ├── directives.md
│   │   ├── opcodes.md
│   │   ├── omf-format.md
│   │   └── rez-language.md
│   └── tutorials/
│       ├── hello-world.md
│       ├── nda-tutorial.md
│       ├── game-development.md
│       └── debugging.md
│
├── examples/                   # Example projects
│   ├── hello-world/
│   ├── simple-nda/
│   ├── graphics-demo/
│   └── game-template/
│
└── .github/
    └── workflows/
        ├── build.yml
        ├── test.yml
        └── release.yml
```

---

## Standard Library Design

### Philosophy

1. **Batteries included** - Common operations should be one macro call
2. **Zero overhead** - Unused macros cost nothing
3. **Consistent naming** - `_ToolCall` for tools, `Op` suffix for operations
4. **Well documented** - Each macro has usage example

### Naming Conventions

```asm
; Tool calls: _ToolName
_QDStartUp
_NewWindow
_GetNextEvent

; Operations: VerbNoun
Add16
MulFixed
CopyString

; Constants: UPPER_SNAKE_CASE
SCREEN_WIDTH
EVENT_MASK_ALL
ERROR_FILE_NOT_FOUND

; Macros: _MacroName or MacroName
_PushLong
_PullLong
SaveRegs
RestoreRegs
```

### Documentation Format

```asm
;-----------------------------------------------------------
; _DrawString - Draw Pascal string at current pen location
;
; USAGE:
;   _DrawString MyString
;
; INPUT:
;   String address (pushed as long pointer)
;
; OUTPUT:
;   None
;
; REGISTERS AFFECTED:
;   A, X, Y (not preserved)
;
; EXAMPLE:
;   _MoveTo #100,#50
;   _DrawString HelloStr
;   ...
;   HelloStr DC.B 12,'Hello World!'
;
; SEE ALSO:
;   _DrawText, _DrawCString
;-----------------------------------------------------------
        MACRO
&lab    _DrawString &str
&lab    pea ^&str
        pea &str
        ldx #$A504
        jsl $E10000
        MEND
```

---

## Implementation Phases

### Phase 1: Foundation (Weeks 1-2)
- [x] Windows build system working
- [x] GitHub Actions CI/CD
- [x] Pre-built release binaries
- [ ] Fix any v2.0.0 bugs discovered (ongoing maintenance)

### Phase 2: Core Tools (Weeks 3-6)
- [x] Resource compiler (reziigs)
- [x] Standard macro library (stdlib)
- [x] Basic emulator integration

### Phase 3: Developer Experience (Weeks 7-10)
- [x] VS Code extension (syntax + LSP)
- [ ] VS Code build/debug integration (tasks + DAP)
- [x] Project templates
- [x] Enhanced documentation

### Phase 4: Advanced Features (Weeks 11-16)
- [x] LSP server
- [ ] Debug symbol format
- [ ] Debug adapter (DAP)
- [x] Unit test framework

### Phase 5: Ecosystem (Ongoing)
- [x] Package manager (design + local install)
- [ ] Package registry + dependency resolution
- [ ] Online playground
- [ ] Community building

### Phase 10: C Compiler (Complete)
- [x] cciigs C front-end (C89/C99/C11/C23)
- [x] libcg shared code generator (p-code IR → 65816)
- [x] sigdb-driven toolbox lowering via `<iigs/tbox.h>`; ~203 e2e tests passing

### Phase 11: Pascal Compiler (Complete)
- [x] pciigs Pascal front-end (ISO 7185 + ORCA-compatible extensions)
- [x] Shared libcg backend (same as cciigs)
- [x] 201 e2e tests passing

---

## Success Metrics

### Adoption Metrics

| Metric | Target (Year 1) |
|--------|-----------------|
| GitHub stars | 200+ |
| Monthly downloads | 500+ |
| Active projects using Rosetta Toolchain | 20+ |
| Community packages | 10+ |
| Documentation pages | 50+ |

### Technical Metrics

| Metric | Target |
|--------|--------|
| Test coverage | 80%+ |
| Build time (clean) | < 30 seconds |
| Platforms supported | 6 (Win x64/x86, Mac x64/ARM, Linux x64/ARM) |
| CTest pass rate | 100% (201/201, serial) |

### Community Metrics

| Metric | Target |
|--------|--------|
| Discord/Forum members | 100+ |
| Contributors | 5+ |
| Issues resolved (monthly) | 90%+ |
| Documentation completeness | 95%+ |

---

## Appendices

### Appendix A: Competitive Feature Matrix (Detailed)

| Feature | Rosetta Toolchain 2.3 | Rosetta Toolchain+Plan | Merlin32 | cc65 | ORCA/M |
|---------|--------------|--------------|----------|------|--------|
| MPW Syntax | ✅ | ✅ | ❌ | ❌ | ✅ |
| Merlin Syntax | ❌ | ❌ | ✅ | ❌ | ❌ |
| ca65 Syntax | ❌ | ❌ | ❌ | ✅ | ❌ |
| OMF v2.1 | ✅ | ✅ | ❌ | Partial | ✅ |
| Multi-segment | ✅ | ✅ | ❌ | Limited | ✅ |
| Resource Compiler | ✅ | ✅ | ❌ | ❌ | ✅ |
| Linker | ✅ | ✅ | ❌ | ✅ | ✅ |
| C Compiler | ✅ (cciigs) | ✅ | ❌ | ✅ | ✅ |
| Decompiler | ✅ | ✅ | ❌ | ❌ | ❌ |
| IDE Extension | ⚠️ (syntax + LSP) | ✅ | ❌ | ✅ | ❌ |
| LSP Support | ✅ | ✅ | ❌ | ❌ | ❌ |
| Debugging | ⚠️ (symbols + LSP) | ✅ | ❌ | ✅ | ❌ |
| Unit Testing | ✅ | ✅ | ❌ | ❌ | ❌ |
| Package Manager | ⚠️ (local install) | ✅ | ❌ | ❌ | ❌ |
| Optimizer | ✅ | ✅ | ❌ | ✅ | ❌ |
| Cross-platform | ✅ | ✅ | ✅ | ✅ | ❌ |
| Open Source | ✅ | ✅ | ✅ | ✅ | ✅ |
| Active Development | ✅ | ✅ | Slow | ✅ | ❌ |

### Appendix B: Unified Compiler Backend (cciigs/pciigs)

The Rosetta Toolchain includes high-level language compilers that share a unified backend:

| Compiler | Language | Status |
|----------|----------|--------|
| **cciigs** | ANSI C (C89/C99/C11/C23) | Complete |
| **pciigs** | ISO 7185 Pascal + ORCA-compatible extensions | Complete |

#### Architecture

```
┌──────────────┐     ┌──────────────┐
│   cciigs     │     │    pciigs    │
│  C Frontend  │     │Pascal Frontend│
└──────┬───────┘     └──────┬───────┘
       │  P-code IR         │  P-code IR
       ▼                    ▼
┌─────────────────────────────────────┐
│              libcg                   │
│      Unified Code Generator          │
│  P-code → 65816 → Rosetta ASM       │
└─────────────────────────────────────┘
               │
               ▼
        ┌────────────┐
        │  .asm file │
        └─────┬──────┘
              ▼
        ┌────────────┐
        │  asmiigs   │
        └─────┬──────┘
              ▼
        ┌────────────┐
        │  linkiigs  │
        └─────┬──────┘
              ▼
        ┌────────────┐
        │  .omf file │
        └────────────┘
```

#### Design lineage

The unified backend was implemented independently. Its architecture was informed
by studying the *published* ORCA compiler design — the three-stage CGI -> Gen ->
Native code-generator structure that the ORCA-C and ORCA-Pascal compilers describe
— rather than by reusing any ORCA code. Where ORCA writes OMF object files
directly, Rosetta Toolchain emits assembly text for asmiigs (`asm_emit`). The Pascal-specific
opcodes (sets, ranges, nested procedures) follow the same published shape. **No
ORCA source was copied or ported.** ORCA is a trademark of its respective owner;
Rosetta Toolchain is neither derived from nor affiliated with it.

#### Documentation

- [P-code Reference](apps/cciigs/docs/PCODE_REFERENCE.md)

#### Building

```bash
cd build
cmake ..
cmake --build . --target cciigs
```

### Appendix C: OMF v2.1 Reference

Rosetta Toolchain implements Apple's Object Module Format v2.1 end to end: `linkiigs` emits OMF v2.1
load files (segments, relocation dictionary, ExpressLoad), and `dumpiigs` is a record-level
OMF dumper for inspection. The format codec lives in
[`libs/lib65816/src/omf.c`](libs/lib65816/src/omf.c) (file I/O) and
[`libs/lib65816/src/omf_records.c`](libs/lib65816/src/omf_records.c) (record-level codec),
with public headers `lib65816_omf.h` / `lib65816_omf_records.h`. See the
[Rosetta Toolchain Reference](docs/REFERENCE.md) and [Architecture](docs/design/ARCHITECTURE.md) for
the segment and relocation model.

### Appendix D: Rez Language Subset

The supported Rez syntax (resource types, `$"…"` hex data blocks, `rIcon` / `rMenuBar` /
`rVersion` / etc.) is documented in section *1.3 Resource Compiler (reziigs)* above under
"Rez Language Subset". It is implemented by the `reziigs` lexer, parser, type, and output
modules under [`apps/reziigs/`](apps/reziigs/).

### Appendix E: 65816 Quick Reference

`asmiigs` is the MPW-dialect 65816 assembler. The authoritative opcode encoding and
addressing-mode tables live in
[`libs/lib65816/src/opcodes.c`](libs/lib65816/src/opcodes.c) with the public header
[`libs/lib65816/include/lib65816_opcodes.h`](libs/lib65816/include/lib65816_opcodes.h);
a disassembly opcode table is specified in
[`stdlib/primitives/system/disasm_65816_table.spec.md`](stdlib/primitives/system/disasm_65816_table.spec.md).

---

## Document History

| Version | Date | Changes |
|---------|------|---------|
| 1.0.0 | 2025-12-27 | Initial roadmap document |
| 2.0.0 | 2026-04-23 | Expanded feature tiers; v2.x status snapshots |
| 2.1.0 | 2026-07-14 | Currency pass: purged stale v2-era status/counts; aligned to 13 CLI tools + 4 libraries and 126/126 CTest (the figure current at that release); recorded internal byte-identical validation and owned interfaces; fixed broken links |

---

*This roadmap represents the vision for Rosetta Toolchain v2.x development. Priorities and timelines may be adjusted based on community feedback and contributor availability.*
