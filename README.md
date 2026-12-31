# Rosetta Toolchain

[![CI](https://github.com/BradHawthorne/rosetta/actions/workflows/ci.yml/badge.svg)](https://github.com/BradHawthorne/rosetta/actions/workflows/ci.yml)
[![Version](https://img.shields.io/badge/version-3.2.2-blue.svg)](https://github.com/BradHawthorne/rosetta/releases)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20%7C%20macOS%20%7C%20Linux-lightgrey.svg)]()

> **Early release.** The toolchain is under active development. Bug reports, feature suggestions, and design input are welcome via [GitHub Issues](https://github.com/BradHawthorne/rosetta/issues). MIT licensed — see [LICENSE](LICENSE).

**A cross-platform development toolchain and source recovery system for the Apple II family**

Rosetta Toolchain is a development toolchain for the Apple IIgs (65816), Apple IIe/IIc (65C02), and Apple II/II+ (6502). It includes assembler, linker, disassembler, C and Pascal compilers, resource compiler, disk image tools, and a dedicated ROM explorer. It runs on Windows, macOS, and Linux.

**Shared foundation.** Multiple product trees (game engines, OS bring-up, hardware work, archaeology) consume this toolchain and the instrumented gssquared fork. Product sessions often drive enhancements here; public contracts stay general. See [`docs/SHARED_FOUNDATION.md`](docs/SHARED_FOUNDATION.md).

The centerpiece is **CIDAR** (Context-Informed Disassembly and Automated Recovery) — give it a raw Apple II binary and it recovers structured, reassemblable source code with named functions, hardware equates, string detection, and branch annotations:

```asm
; ---------------------------------------------------------------------------
; check_value  [2 calls]
;   Called by: data_001AE1, check_value_L3
;   Keys: KEY_SPACE, KEY_LEFT, KEY_RIGHT, KEY_RETURN
; ---------------------------------------------------------------------------
check_value cmp  #$80
            bcc  check_value_L1  ; if A < $80
            cmp  #KEY_SPACE
            bcs  check_value_L1  ; if A >= KEY_SPACE
            cmp  #KEY_LEFT
            beq  check_value_L1  ; if A == KEY_LEFT
            cmp  #KEY_RIGHT
            beq  check_value_L1  ; if A == KEY_RIGHT
            cmp  #KEY_RETURN
            beq  check_value_L1  ; if A == KEY_RETURN
            and  #MASK_NORMAL
check_value_L1 rts
```

**Code Archaeology Validation** — tested on 10 real Apple II binaries (1980-1988 games, utilities, language runtimes) with zero crashes:

| Type | Size | Score | Functions | Equates | Strings |
|------|------|-------|-----------|---------|---------|
| Arcade game (1980) | 16KB | 5/5 | 84 | 113 | 76 |
| Adventure game (1980) | 30KB | 5/5 | 70 | 77 | 392 |
| CRPG, main overlay (1983) | 17KB | 5/5 | 52 | 76 | 670 |
| CRPG, world overlay (1983) | 26KB | 5/5 | 22 | 68 | 165 |
| Disk utility (1981) | 20KB | 5/5 | 11 | 106 | 256 |
| Backup utility | 23KB | 5/5 | 20 | 181 | 395 |
| Flight simulator (1987) | 30KB | 5/5 | 4 | 138 | 351 |
| Language runtime (Logo) | 28KB | 5/5 | 10 | 118 | 247 |
| Educational game (1981) | 15KB | 5/5 | 44 | 92 | 219 |
| Educational math tool | 30KB | 5/5 | 3 | 53 | 88 |

All recovered source round-trips to byte-identical binaries via asmiigs.

**[Quick start](docs/guides/QUICKSTART.md)** | **[Build from source](#quick-start)** | **[Release scope and known issues](docs/RELEASE_3.0.md)**

Release archives for Windows, macOS and Linux are published on the [Releases](https://github.com/BradHawthorne/rosetta/releases) page together with `SHA256SUMS.txt`. Until a release is published there, build from source as shown in the quick start.

## Tool status in 3.2.2

The full triage, with the evidence for each call, is in [docs/RELEASE_3.0.md](docs/RELEASE_3.0.md).

| Component | Status in 3.2.2 |
|---|---|
| asmiigs (assembler), linkiigs (linker), reziigs (Rez compiler), dumpiigs (OMF dumper) | Production |
| diskiigs (disk images) | Production for ProDOS, 2IMG and DOS 3.x images |
| deasmiigs (disassembler) | Production for disassembly and the OMF round trip; source-recovery features experimental |
| Toolbox call macros, and the `sys16`, `nda` and `tool` templates | Production; the `cda` template is experimental at run time |
| rosetta (command-line wrapper) | Production for `new` and `build` |
| cciigs (C compiler), pciigs (Pascal compiler), runtime library | Preview (experimental) |
| lspiigs, runiigs, fesextract, romiigs | Preview (experimental) |

Hosts: Windows, macOS and Linux. A C11 compiler and CMake 3.16 or newer build the tools from source.

---

## Current Status

Dated measurement log, newest first. The table above is the 3.2.2 summary; older bullets are kept as they were measured.

- **Release 3.0.0 (planned 2026-12-25), measured 2026-12-17.** Which tools are production
  and which are experimental, the known issues and the local oracle release gate are in
  [`docs/RELEASE_3.0.md`](docs/RELEASE_3.0.md); first steps in
  [`docs/guides/QUICKSTART.md`](docs/guides/QUICKSTART.md). Linux Release CTest: 961
  registered, 961 passed, 35 skipped with declared reasons (licensed corpora and the private oracle checkout absent).
  Local oracle release gate (GS/OS 6.0.1 source and ORCA libraries present): 14 of 14
  required gates passed, including `deasmiigs_linked_roundtrip` (DSM-140 fixed). The
  2026-11-20 bullet below is kept as measured then; its two failures are fixed.
- **CTest, measured 2026-11-20 (build-dev, `-j 8`): 929 run, 923 pass, 4 skip (exit 77), 2 fail.** The two failures are known
  and stay failing until fixed: `no_private_paths` and `deasmiigs_linked_roundtrip` (ledger
  DSM-140). Tests now can skip: several registrations use `SKIP_RETURN_CODE 77`. The
  2026-08-28 figures below are kept as measured then.
- **154 of 155 CTest passing** (serial, measured 2026-08-28). The one failure,
  `byte_diff_ad35driver`, is failing correctly: the in-flight assembler work fixes an ORCA
  `RECORD`/`DSECT` mis-assembly that the committed golden encodes, so the golden needs
  re-baselining rather than the code reverting.
  Three things the older "126/126, a few skip gracefully" phrasing got wrong, all
  measured: 155 registrations are **146 distinct programs** (nine binaries are registered
  twice under two names); the count varies with which Python the machine resolves; and
  **nothing in the repository can report as skipped** — no test sets `SKIP_RETURN_CODE`,
  `SKIP_REGULAR_EXPRESSION`, `DISABLED` or `WILL_FAIL`, so a conditionally-registered test
  either registers and runs or is absent entirely. `byte_diff_ad35driver` in particular
  *fails* on a clean checkout rather than skipping, because it is gated on its tracked
  reference but assembles a source that is never shipped
- Ongoing adversarial hardening: round-1 and round-2 critical/high defects
  cleared across the toolchain (input-validation guards); see `CHANGELOG.md`
- 10/10 CIDAR stress test binaries scoring 5/5 (code archaeology validation)
- Full compile → assemble → link pipeline producing working Apple IIgs S16 executables (integer + float)
- New flag-gated **default-OFF** OMF-writer features (byte-identical when off):
  `--super-interseg`, `--wide-reloc`.  (`asmiigs --help` lists `--super-interseg` as of
  2026-11-20. Since 2026-11-17 `--super-interseg`
  has no environment-variable alias, ledger ASM-187; `--honor-org`, which nothing read,
  was removed with ledger ASM-190.)
  **Correction (2026-08-28):** these are wired in the **asmiigs** OMF writer
  (`apps/asmiigs/src/main.c:376,382`) but appear zero times in `asmiigs --help`; on
  **linkiigs** all three were accepted and printed
  `warning: --X is not yet implemented (accepted but has no effect)`. `-E`/`--expressload`
  is likewise a no-op: a link with and without it is byte-identical. Ledger **LNK-06**,
  **DOC-04**
- Several OMF reader/writer behaviors are **on by default** and individually
  overridable via env var or CLI flag (set the flag to `0` to restore the prior
  behavior):
  - OMF `$EB`-`$EE`/`$F3` expression records are always evaluated per the OMF
    spec (lib65816 / liblink / linkiigs). Ledger LNK-67 removed `--eval-expr`
    (now refused) and `ROSETTA_EVAL_EXPR` (`=0` left placeholder zeros).
  - **`--tool-emit` / `ROSETTA_TOOL_EMIT`** — the `_TOOL`/`.TOOL` self-numbering
    typed toolbox-call statement (and the `_GSOSREC`/`_GSOSCALL` family) emit by
    default; `=0` restores fail-loud.
  - **`--strict-emit` / `ROSETTA_STRICT_EMIT`** — fail-loud over the silent-lossy
    emit paths (DP-direct / ACTR / >64K-reloc); `=0` restores the
    historical soft-warning.  (MNOTE is no longer one: it follows ORCA/M's
    error levels and `MERR`, ledger ASM-196.)
  - **`--no-relax-branches`** — opts out of the branch-narrowing relax pass
    (default on). The `ASM_BRANCH_NARROW` environment override was removed by
    ledger ASM-184.
  - A codegen error (INCBIN cannot open, FILL overflow, ...) always fails the
    assembly: no object, exit 1. `ASM_FAIL_ON_CODEGEN_ERROR=0` and its brief
    successor `--no-fail-on-codegen-error` are gone (ledger ASM-197, ASM-199).
- cciigs C → toolbox lowering and the reziigs typed-template encoder landed as
  MVP keystones (proven end to end; broadening phases remain — see
  `CHANGELOG.md`)
- SANE floating-point: the compilers emit real 80-bit SANE Extended float operations that dispatch to the FP816 toolset (`LDX #$090A / JSL $E10000`), with SANEStartUp/ShutDown wiring. A self-contained 16.16 fixed-point runtime (`rt_fixed.s`, selected with `-ffixed`) is a drop-in replacement — including transcendentals (Sin, Cos, Sqrt, Exp, Ln, Arctan) — for programs that avoid the SANE dependency
- Shared runtime library (`rt.s` ~5,600 lines + `crt0.s`) with 16/32/64-bit arithmetic, Pascal I/O, memory management, strings, sets, and SANE float operations; the optional `rt_fixed.s` (~1,450 lines) supplies the fixed-point alternative
- See [`docs/STATUS.md`](docs/STATUS.md) for detailed status

---

## Architecture

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                       ROSETTA TOOLCHAIN v3.2.2                              │
│             Apple II Family Cross-Development & Source Recovery             │
└─────────────────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────────────────┐
│                              DEVELOPMENT TOOLS                               │
├─────────────┬──────────────┬──────────────┬───────────────┬─────────────────┤
│   rosetta   │   asmiigs    │   linkiigs   │   reziigs     │    deasmiigs    │
│ ┌─────────┐ │ ┌──────────┐ │ ┌──────────┐ │ ┌───────────┐ │  ┌───────────┐  │
│ │   CLI   │ │ │Assembler │ │ │  Linker  │ │ │Resource   │ │  │Source     │  │
│ ├─────────┤ │ ├──────────┤ │ ├──────────┤ │ ├───────────┤ │  │Recovery   │  │
│ │ Wrapper │ │ │• 65816   │ │ │• Multi-  │ │ │• Rez      │ │  ├───────────┤  │
│ │         │ │ │• ext32   │ │ │  segment │ │ │  Syntax   │ │  │• CIDAR    │  │
│ │ rosetta │ │ │  26 ISA  │ │ │• Libraries││ │• Resources│ │  │  Pipeline │  │
│ │ new/run │ │ │• STRUCT  │ │ │• Tool    │ │ │           │ │  │• 51 modules│  │
│ └─────────┘ │ └──────────┘ │ └──────────┘ │ └───────────┘ │  └───────────┘  │
├─────────────┴──────────────┴──────────────┴───────────────┴─────────────────┤
│                            HIGH-LEVEL COMPILERS                              │
├───────────────────────────────────┬─────────────────────────────────────────┤
│            cciigs                 │              pciigs                      │
│  C Compiler (C89/C99/C11/C17/C23) │      Pascal Compiler (ISO 7185)         │
│      ┌──────────────┐             │       ┌──────────────┐                  │
│      │ scanner      │             │       │ scanner      │                  │
│      │ preprocessor │             │       │ parser       │                  │
│      │ parser/AST   │             │       │ types/sema   │                  │
│      │ types/sema   │             │       └──────┬───────┘                  │
│      └──────┬───────┘             │              │                          │
│             └─────────────┬───────┴──────────────┘                          │
│                           ▼                                                 │
│                    ┌────────────┐                                            │
│                    │   libcg    │  Shared Code Generator                     │
│                    │ p-code IR  │  6-pass optimizer                          │
│                    │ 65816 gen  │  native peephole                           │
│                    └────────────┘                                            │
├─────────────────────────────────────────────────────────────────────────────┤
│                          RUNTIME LIBRARY (stdlib/)                           │
│  ┌──────────────────────────────────────────────────────────────────────┐   │
│  │  crt0.s  │  rt.s (~5,600 lines)                                     │   │
│  │  Native  │  • 16/32/64-bit arithmetic  • Pascal I/O (Write/Read)    │   │
│  │  mode +  │  • Memory (NEW/DISPOSE)     • Strings (~SCMP)            │   │
│  │  SANE    │  • Set operations (8 ops)   • SANE float (80b Extended)  │   │
│  └──────────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────────┘
       │              │              │              │                │
       ▼              ▼              ▼              ▼                ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                            SHARED LIBRARIES                                  │
├─────────────────┬────────────────────┬──────────────────────────────────────┤
│    lib65816     │      liblink       │               libdisk                │
│ ┌─────────────┐ │ ┌────────────────┐ │  ┌────────────────────────────────┐  │
│ │• CPU Logic  │ │ │• Relocation    │ │  │• ProDOS Filesystem             │  │
│ │• OMF I/O    │ │ │• Archives      │ │  │• Disk Image (PO/2IMG)          │  │
│ │• Simulator  │ │ │• ExpressLoad   │ │  │• File Management               │  │
│ └─────────────┘ │ └────────────────┘ │  └────────────────────────────────┘  │
└─────────────────┴────────────────────┴──────────────────────────────────────┘

                        COMPILATION PIPELINE (complete)
  ┌──────────┐    ┌──────────┐    ┌──────────┐    ┌──────────────────────┐
  │ cciigs / │ →  │ asmiigs  │ →  │ linkiigs │ →  │  S16 Executable     │
  │ pciigs   │    │ .s → .omf│    │ crt0.omf │    │  (runs on IIgs)     │
  │ .c/.pas  │    │          │    │ user.omf │    │                     │
  │   → .s   │    │          │    │ rt.omf   │    │                     │
  └──────────┘    └──────────┘    └──────────┘    └──────────────────────┘
```

Auxiliary tools (covered below) round out the suite: `dumpiigs` (record-level
OMF object dumper), `fesextract` (GS/OS front-end-surface extractor / contract
linter), `lspiigs` (language server), `runiigs` (emulator launcher), and the
`rosetta` unified CLI.

---

## CIDAR: Source Recovery Pipeline

**CIDAR** (Context-Informed Disassembly and Automated Recovery) is deasmiigs's multi-pass source recovery system. It transforms raw Apple II/IIgs binaries into structured, human-readable assembly source that reassembles to byte-identical output.

### What CIDAR Produces

Given a raw binary, CIDAR generates structured output with named functions, equates, and annotations:

```asm
; === Hardware Equates ===
SPKR        EQU $C030    ; Speaker toggle
KBD         EQU $C000    ; Keyboard data + strobe
CLRKBD      EQU $C010    ; Clear keyboard strobe

; === Monitor ROM ===
HOME        EQU $FC58    ; Clear screen
VTAB        EQU $FC22    ; Set vertical tab position
COUT        EQU $FDED    ; Character output

; === Applesoft BASIC ROM ===
MOVFM       EQU $EAF9    ; Move FAC from memory
FADD        EQU $E7BE    ; Floating-point add

; ===================================================================
; DISPLAY SECTION
; ===================================================================

; ---------------------------------------------------------------------------
; draw_hgr_line  [4 calls]
;   Called by: draw_missile, draw_city, draw_explosion, main_game_loop
;   Calls: HPOSN, HGLIN
;   Hardware: HGR page 1
;   Preserves: Y
; ---------------------------------------------------------------------------
draw_hgr_line
            jsr  HPOSN
            jmp  HGLIN

; ---------------------------------------------------------------------------
; read_keyboard  [2 calls]
;   Calls: HOME, VTAB
;   Hardware: KBD, CLRKBD
;   Keys: KEY_RETURN, KEY_ESC, KEY_SPACE
; ---------------------------------------------------------------------------
read_keyboard
            lda  KBD              ; if A >= $80 (key pressed)
            bpl  read_keyboard
            sta  CLRKBD
            cmp  #KEY_RETURN      ; if A == KEY_RETURN
            beq  loc_0012A0
```

### Pipeline Passes (26 iterations)

CIDAR runs the following analysis and transformation passes:

| Pass | Name | Description |
|------|------|-------------|
| 1A | Hardware equates | Substitute $C030 with SPKR, $FC58 with HOME, etc. |
| 1B | Standard equate files | Ship apple2.equ, apple2rom.equ, prodos.equ, iigs.equ |
| 1C | Constant extraction | CMP #$8D becomes CMP #KEY_RETURN with keyboard context |
| 2A | String directives | ASC "HELLO" / DB "text" instead of raw hex |
| 2B | Typed data directives | DB, DW, DS instead of HEX dumps |
| 2C | Table structure | Jump tables as DW label1, label2; pointer tables resolved |
| 3B | DP variable inference | Zero-page access patterns yield zp_ptr_XX, zp_var_XX names |
| 3C | Stack frame docs | Register preservation annotations (Preserves: A X Y) |
| 4A | Pattern-based naming | Hardware access, ROM calls, opcode patterns yield names |
| 4C | Name propagation | Callee/caller propagation (draw_sprite_helper from draw_sprite) |
| 5A | Function summaries | Callers, callees, ROM calls, hardware I/O, key checks |
| 5B | Branch conditions | Inline `; if A == KEY_ESC` / `; if X < $03` comments |
| 5C | Section headers | DISPLAY, INPUT, SOUND, GAME LOGIC groupings |
| 6D | Quality metrics | Star rating, coverage stats, recovery dashboard |
| 8 | Inline param detection | TSX+LDA $0103,X idiom for inline data after JSR |
| 9 | Context-aware KEY_* | Keyboard constants only in functions that read KBD |
| 10-16 | ROM equate expansion | Applesoft FP math, HGR graphics, convergence loop |
| 17-18 | Re-trace fixes + gap recovery | Phase 5/6 convergence fixes, small code gap recovery |
| 19 | Quality convergence | Iterative name propagation, branch label naming, AI-assisted naming |
| 20-24 | Hardening campaign | 50+ compiler/runtime bug fixes, zero remaining bugs |
| 25 | Quality scoring | False function filter, fallback naming, 10/10 binaries at 5/5 |
| 26 | Deep audit + BLOAD xref | 14 cross-component fixes, SANE float, BLOAD/memory xref |

### Round-Trip Validation

Byte-identical round-trip is CIDAR's design invariant. For 3.2.2 the 65816 OMF
round trip holds: deasmiigs_roundtrip_65816, deasmiigs_linked_roundtrip and the
related OMF round-trip tests reassemble to the original bytes. Raw (non-OMF) binaries
previously rewrote low absolute addresses as if the image were an OMF segment: a
program loaded at $6000 turned STA $0400 into a store to $6400, on 6502, 65C02
and 65816. That rewrite is disabled for raw input, and deasmiigs_opus_raw_low_address
checks disassembly and reassembly at load addresses $2000, $6000 and $8000. The ABM (Muse Software, 1980) test binary scores **5/5** on the quality dashboard:

```
=== Source Recovery Quality Report ===
Binary:     16384 bytes (4127 code, 12257 data)
Labels:     441 total (279 named, 162 auto)
Functions:  84 total, 81 named (96%)
Equates:    113 substituted
Strings:    76 detected
DP/Consts:  73 inferred
Conditions: 95 branch annotations
Labels:     63% named
Overall:    [*****] (5/5)
```

### CIDAR Command-Line Usage

```bash
# Full source recovery with equates, clean output, and quality report
deasmiigs binary.bin --cpu 6502 --format binary --load 0x0800 --entry 0x0800 \
    --apple2-rom --equates --clean --quality-report -o recovered.s

# Disassemble an OMF binary (IIgs)
deasmiigs program.omf --equates --clean -o source.s

# Round-trip validation
deasmiigs program.omf --validate
```

### Toolbox selectors in the analysis export

For a recognized IIgs dispatcher call, `--export-analysis` writes the
instruction address and a `toolbox_num` in `call_sites`. The internal number
packs the tool set into the high byte and the function into the low byte.
The immediate loaded into X has the reverse byte order. For example,
`LDX #$0A15` loads the selector for NewModalDialog. The call site stores
`0x150A` and the pattern description shows the original `$0A15`.
Resolve the two fields against the tool set and function columns of
`data/sigdb.tsv`. Leave sites without a known selector unresolved.

### Archaeology Tools (Python)

The `tools/` directory includes Python tools for Apple II game data archaeology:

| Tool | Purpose |
|------|---------|
| `u3_roster.py` | Ultima III character roster viewer/editor (20 slots, BCD-encoded) |
| `u3_bestiary.py` | Ultima III monster bestiary viewer/editor (columnar MON files) |
| `u3_map.py` | Ultima III map viewer — overworld, town, and dungeon rendering |
| `mh_tools.py` | Mystery House data extractor — messages, rules, graphics, rooms |
| `cidar_annotate.py` | CIDAR annotation management — stats, validation, export, rename |
| `gen_tbox.py` | Generate the owned cciigs toolbox headers from `data/sigdb.tsv` |
| `verify_sigdb.py` | Validate the owned toolbox signature database (call numbers, ABI kinds) |

The `scripts/` directory includes utility scripts:

| Script | Purpose |
|--------|---------|
| `analyze_binary.py` | Classify and summarize an unknown Apple II binary |
| `extract_sprites.py` | Extract and visualize Apple II shape tables |
| `extract_sound.py` | Extract sampled / synthesized sound data |
| `generate_equates.py` | Generate `.equ` include files from the equate sources |
| `omf_compare.py` / `omf_image_diff.py` | Diff two OMF objects / linked images record-by-record |
| `roundtrip_test.py` | Disassemble → reassemble → byte-compare a corpus |
| `archaeology_validate.py` | Batch-run CIDAR over a title corpus and score recovery |

---

## Additional Tools

### Unified Workflow (`rosetta`)
Rosetta Toolchain provides a single command-line tool to manage your projects:

```bash
# Create a new project from template
rosetta new sys16 my_app

# Build the project
rosetta asm src/main.s -o build/main.omf

# Tests are run by CTest from the build directory (there is no rosetta test command)
# ctest --output-on-failure

# Launch in emulator (automatically packages disk image)
rosetta run build/main.sys16
```

### Language Server (`lspiigs`)
LSP implementation for IDE integration (VS Code, Neovim, etc.):
- **Validation**: Real-time syntax and opcode checking
- **Completion**: Suggestions for mnemonics and directives
- **Hover**: Documentation for opcodes, cycles, and addressing modes
- **Navigation**: Go to Definition for labels and equates
- **Semantic Tokens**: Labels, mnemonics, directives, numbers, strings, comments
- **Formatting**: Whitespace normalization and cleanup

The VS Code extension lives in `tools/vscode-rosetta/`.

### Package Manager
There is no rosetta pkg command and no separate pkgiigs binary. Project
templates are created with rosetta new.

### Integrated Simulator & Testing
The `lib65816` library includes a headless CPU simulator:
- **Unit Testing**: `TEST` blocks in assembly code executed during build
- **Cycle Counting**: Precise timing verification
- **ext32 Verification**: Test 32-bit code without hardware

### ROM Explorer (`romiigs`)
Python/PySide6 GUI for Apple IIgs ROM archaeology (~74,500 lines, ~1,260 tests):
- **Component-aware navigation** — knows ROM 01 and ROM 03 layouts with 16 firmware components (Serial, SmartPort, Monitor, QuickDraw, Memory Manager, Sound Manager, etc.)
- **65816-aware disassembly** — 256-opcode, 25-addressing-mode disassembler with M/X/E flag tracking for correct variable-width instruction decoding
- **Automatic region classification** — six heuristic detectors (vectors, fill, strings, code, tables, pointers) classify bytes into 19 region types, color-coded in an interactive memory map
- **Six types of auto-comments** — hardware I/O names, Toolbox call decoding (`LDX #$xxxx / JSL $E10000`), GS/OS/ProDOS calls, processor mode changes, common idioms, branch context
- **AI-assisted annotation** — connect to a local Ollama LLM for per-instruction annotations with accept/edit/reject review workflow. Chunks at function boundaries, uses 21 toolbox API reference docs as context
- **ROM comparison** — component-aware side-by-side diffing with match percentages, IPS/BPS patch export
- **Toolbox documentation** — 21 API reference files (Memory Manager, QuickDraw, Event Manager, Window Manager, etc.) with architecture diagrams and stack frame layouts
- **Rosetta Toolchain integration** — import listing files, validate assembled source against ROM binary, round-trip verification

### Disk Tools (`diskiigs`)
Built-in ProDOS disk image support:
- Create `.po` and `.2mg` images
- Add files with specific file types/aux types
- Used automatically by `rosetta run`
- `libdisk` supports directory creation and recursive delete

### Resource Compiler (`reziigs`)
Rez-syntax resource compiler with a typed-template encoder
(`apps/reziigs/src/encoder.{h,c}`): a fieldspec engine that emits each
`type NAME { ... }` field at its correct width/encoding instead of a type-blind
heuristic. Custom `type{}` fieldspecs, labels, and layout expressions
(`$$Countof(NAME)`, `$$Word(label)`, label arithmetic such as rIcon's size word)
are evaluated after the body is laid out, and are byte-exact on the fixed-layout chrome
types (rMenuItem, rWindParam1, rMenuBar, rStringList, cross-checked vs
`TypesIIGS.r`; `test_encoder.c`, 15/15). MVP keystone — types using a
not-yet-supported fieldspec fall back to the prior behavior.

### OMF Object Dumper (`dumpiigs`)
Record-level OMF object dumper (the I-DUMPOBJ analog): walks an `.omf`/object
file and prints each segment header and body record for low-level inspection and
diffing.

### GS/OS Front-End-Surface Extractor (`fesextract`)
Statically parses the GS/OS 6.0.1 toolbox dispatch tables and class-1 file-call
ABI into a single frozen, hashable front-end contract, then checks a build
against it — useful for detecting unintended ABI drift while refactoring an
implementation behind a fixed front end. Standalone C11; the committed gate is
its self-contained `--selftest` (ctest `fes_selftest`).

### High-Level Language Compilers (`cciigs`, `pciigs`)

| Compiler | Language | Status |
|----------|----------|--------|
| **cciigs** | ANSI C (C89/C99/C11/C17/C23) | Working — full compile→assemble→link pipeline; ~203 e2e tests; SANE float + 16.16 fixed-point runtime |
| **pciigs** | ISO 7185 Pascal + ORCA syntax compatible extensions | Working — full compile→assemble→link pipeline; 201 e2e tests; SANE float + 16.16 fixed-point runtime |

Both share **libcg** (unified code generator) which provides:
- P-code intermediate representation
- 6-pass p-code peephole optimizer (constant folding, strength reduction, dead code removal)
- 65816 native code generation
- Native peephole optimizer (LDA+PHA→PEA, redundant load elimination, stack adjust merging)
- Assembly text output targeting asmiigs

**cciigs C → toolbox lowering (MVP keystone).** A C call to any sigdb-known
toolbox function lowers in the compiler to the typed toolglue frame
(`LDX #callnum` / `JSL $E10000`): `sema.c` resolves the call name via
`sigdb_find_tool` and emits `cg_emit_toolbox_call`. `tools/gen_tbox.py`
generates `apps/cciigs/include/iigs/tbox.h` (1,275 deterministic prototypes
typed by ABI kind) from `data/sigdb.tsv`, and a cciigs-compiled C program drives
genuine QuickDraw end to end. This is an MVP keystone, not a full backend —
void/word/long/ptr returns + params and the Resource Manager set work; GS/OS
class-1 calls, record-returning calls, and far-data are separable broadening
phases that remain.

---

## Supported Architectures

| Platform | Features | Status |
|----------|----------|--------|
| **Apple IIgs** | 65816 Native, OMF, Toolbox, GS/OS | Tested |
| **Apple IIe/c** | 65C02, ProDOS 8 | Tested |
| **Apple II** | 6502, DOS 3.3 | Tested |
| **ext32** | 32-bit Registers, Linear Addressing | Experimental |

---

## Known Limitations

This is a developer preview. Here's what to expect:

- **C and Pascal compilers produce working Apple IIgs S16 executables for integer and float programs.** The full pipeline (compile → assemble → link) works with a shared runtime library providing 32-bit/64-bit arithmetic, Pascal I/O, memory management, string comparison, set operations, and SANE floating-point (80-bit SANE Extended dispatched to the FP816 toolset, plus an optional self-contained 16.16 fixed-point runtime selectable with `-ffixed`).
- **CIDAR code archaeology has been validated on 10 real Apple II binaries** spanning 1980-1988 (games, copy utilities, language runtimes). More titles — especially with unusual coding techniques or copy protection — may reveal edge cases.
- **romiigs hasn't been tested outside this project.** The GUI works and passes its ~1,260-test suite, but it hasn't had real users yet. Expect rough edges.

Bugs and feedback: [GitHub Issues](https://github.com/BradHawthorne/rosetta/issues)

---

## Project Structure

```
rosetta/
├── apps/                  # Command-line tools
│   ├── rosetta-cli/       #   Unified `rosetta` CLI wrapper
│   ├── lspiigs/           #   Language server
│   ├── runiigs/           #   Emulator launcher
│   ├── asmiigs/           #   Cross-assembler (ORCA / MPW IIGS / APW syntax compatible)
│   ├── linkiigs/          #   Linker (OMF, ExpressLoad, Tool)
│   ├── deasmiigs/         #   Source-recovery engine (51 modules, CIDAR pipeline)
│   ├── reziigs/           #   Resource compiler (typed-template encoder)
│   ├── diskiigs/          #   Disk-image utility
│   ├── dumpiigs/          #   Record-level OMF object dumper (I-DUMPOBJ)
│   ├── fesextract/        #   GS/OS front-end-surface extractor + contract linter
│   ├── cciigs/            #   C compiler (C89/C99/C11/C17/C23)
│   ├── pciigs/            #   Pascal compiler (ISO 7185 + ORCA syntax compatible extensions)
│   └── romiigs/           #   ROM explorer (Python/PySide6 GUI)
├── libs/                  # Shared libraries
│   ├── lib65816/          #   65816 CPU / OMF / simulator
│   ├── libcg/             #   Code generator (p-code IR → 65816)
│   ├── liblink/           #   Linker library (relocation, archives, ExpressLoad)
│   └── libdisk/           #   Disk-image library (ProDOS, 2IMG/PO)
├── interfaces/            # Owned toolbox / GS-OS interface definitions
│   └── owned/orca/        #   ORCA syntax compatible E16.*/M16.* (generated from owned facts)
├── data/                  # Owned fact tables
│   └── sigdb.tsv          #   Toolbox signature database (call numbers, ABI kinds)
├── platform/              # Host-portability layer (Windows/Linux/macOS)
│   ├── include/           #   platform_compat.h, getopt_compat.h, dialect_flags.h, rosetta_version.h
│   └── src/               #   getopt.c (MSVC shim)
├── stdlib/                # Public app-dev standard library + runtime
│   ├── runtime/           #   Shared runtime (rt.s ~5,600 lines, crt0.s, rt_fixed.s)
│   ├── include/           #   Equate files (apple2, apple2rom, prodos, iigs)
│   ├── toolbox|gsos|prodos/  #   Owned, GS/OS-compatible system-call macro sets
│   ├── app|game|graphics|math|string|util|hardware/  #   App-dev primitive libraries
│   ├── primitives/        #   Owned primitive specs (re-authored, stock-hardware)
│   └── examples/          #   Worked examples
├── tools/                 # Archaeology + codegen tools (Python) and VS Code extension
├── scripts/               # Utility scripts (Python)
├── templates/             # Project templates (sys16, cda, nda, tool, boot)
├── docs/                  # Reference documentation (see docs/README.md)
│   ├── api/               #   Toolbox and GS/OS API reference
│   ├── design/            #   Architecture and design documents
│   ├── gsos/              #   GS/OS system documentation
│   ├── guides/            #   User guides
│   ├── hardware/          #   Hardware reference
│   ├── reference/         #   Tool + system reference tables
│   └── rom/               #   ROM bank documentation (FC–FF)
└── validation/            # Validation workflows + logs
```

---

## Quick Start

### Installation

```bash
# Build from source
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### Source Recovery (CIDAR)

```bash
# Recover source from a raw Apple II binary
deasmiigs game.bin --cpu 6502 --format binary --load 0x0800 --entry 0x0800 \
    --apple2-rom --equates --clean --quality-report -o game.s

# Verify round-trip correctness
asmiigs game.s -o game_rebuilt.omf
# Compare LCONST bytes in OMF with original binary
```

### Development Workflow

```bash
# Create a System 16 Desktop App
rosetta new sys16 MyDesktopApp

# Build and run
rosetta asm src/main.s -o build/main.omf
rosetta run build/main.sys16
```

---

## Command Reference

### Core Tools
- **asmiigs**: `asmiigs input.s -o output.omf -l output.lst -I includes/`
- **linkiigs**: `linkiigs main.omf -o app.sys16 -L libs/ -l mylib`
- **reziigs**: `reziigs res.r -o app.res -I includes/`
- **deasmiigs**: `deasmiigs program.omf --equates --clean -o source.s`
- **diskiigs**: `diskiigs make boot.2mg app.sys16`
- **dumpiigs**: `dumpiigs program.omf` (record-level OMF object dump)
- **fesextract**: `fesextract --manifest m --src-root <gsos-src> --out contract.json`

### Source Recovery Flags (deasmiigs)
- `--cpu 6502` / `--cpu 65c02` / `--cpu 65816` - Target CPU (strict opcode validation)
- `--format binary` - Raw binary input (vs OMF)
- `--load ADDR` / `--entry ADDR` - Load and entry addresses for binaries
- `--apple2-rom` - Enable Apple II ROM equate recognition
- `--equates` - Emit equate block and substitute symbolic names
- `--clean` - Suppress machine noise, emit human-readable output
- `--quality-report` - Emit source recovery quality dashboard
- `--bload-report` - Catalog DOS file operations (BLOAD/BSAVE/BRUN) with addresses
- `--memory-xref ADDR:SIZE[:NAME]` - Cross-reference instructions accessing a memory range
- `--validate` - Round-trip validation (disassemble + reassemble + compare)

### Helper Tools
- **rosetta**: `rosetta [new|asm|link|rez|disasm|cc|pc|disk|run|lsp] ...`
- **CTest**: tests are registered in the build and run with `ctest`
- **runiigs**: `rosetta run build/app.sys16`
- **lspiigs**: `rosetta lsp` or `lspiigs`

## Configuration

Rosetta Toolchain resolves tool paths via `rosetta.toml` in the repo root. See
`rosetta.toml.example` and [docs/REFERENCE.md](docs/REFERENCE.md)
for precedence and cache behavior.

---

## Troubleshooting

- [docs/guides/TROUBLESHOOTING.md](docs/guides/TROUBLESHOOTING.md) covers the romiigs GUI: installation, ROM loading, disassembly and export.
- [docs/guides/QUICKSTART.md](docs/guides/QUICKSTART.md) notes the common first-program pitfalls, including giving `linkiigs` a file type (`-t S16`) so GS/OS will launch the output.
- [docs/RELEASE_3.0.md](docs/RELEASE_3.0.md) lists the known issues in 3.0.0.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for build and test commands, coding conventions and the independent-implementation and provenance rule (including `MODE-S` interface provenance) for ORCA, MPW IIGS and APW syntax compatibility. Participation is covered by the [Code of Conduct](CODE_OF_CONDUCT.md).

See [docs/](docs/) for consolidated documentation.

- [docs/design/ARCHITECTURE.md](docs/design/ARCHITECTURE.md) - System architecture and data flow
- [docs/design/DESIGN.md](docs/design/DESIGN.md) - Design notes
- [docs/STATUS.md](docs/STATUS.md) - Implementation status across subsystems
- [docs/REFERENCE.md](docs/REFERENCE.md) - Configuration, templates, stdlib, LSP, disk formats

---

## License

MIT License — see [LICENSE](LICENSE). Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>.

## Trademarks and non-affiliation

ORCA is a trademark of its owner (Byte Works). Apple, APW (Apple Programmer's
Workshop), and MPW (Macintosh Programmer's Workshop) are trademarks of Apple Inc.
Rosetta Toolchain is an independent implementation compatible with ORCA, MPW IIGS, and APW
syntax. It is not affiliated with or endorsed by Byte Works or Apple.

See [`NOTICE.md`](NOTICE.md) and [`docs/legal/ORCA_MPW_APW_IP_AUDIT.md`](docs/legal/ORCA_MPW_APW_IP_AUDIT.md) for the full provenance and IP audit.
