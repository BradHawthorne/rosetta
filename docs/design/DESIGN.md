# Rosetta Design

This document consolidates the design notes for the runtime-verification features
(headless simulator, in-source test framework, debug-symbol export, MLI linting) and
for the `pkgiigs` package manager.

For current implementation and validation status, use:

- `../STATUS.md` — living status snapshot.
- `../internal/AUDIT_REMEDIATION.md` — audit ledger.
- `ARCHITECTURE.md` — tool/library overview and build flow.
- `DEBUG_ROADMAP.md` — the live debug-iteration roadmap this design fed into.

This file captures design **intent** and the **as-shipped** state of each feature. The
four runtime-verification features below were originally planned in January 2026 and are
now **implemented and shipped**. Test coverage is uneven: two are **directly gated by
`ctest`** — the headless simulator (`test_sim`, `test_sim_32`) and the MLI linter
(`asmiigs_lint_off_no_lint_line`, `asmiigs_lint_on_flags_blockio`) — while the in-source
test framework and the four `DEBUG_SYMBOLS` format emitters are shipped **without a
dedicated `ctest` case** (the separate `.debug_info` text sidecar is covered by
`asmiigs_debug_info_sidecar`). Each section records how the shipped code diverged from the
initial sketch. The package-manager section remains a **design for an aspirational tool**
— `pkgiigs` is not built by default (see `../../CMakeLists.txt`).

---

## Runtime-Verification Features

**Last reviewed:** July 14, 2026 · **Status:** shipped (see per-section notes).

### Overview

These features close the gap between static assembly/analysis and dynamic
verification/debugging. All four are present in the tree; the **Test coverage** column
below states precisely which are directly gated by `ctest` and which are shipped without a
dedicated test:

| # | Feature | Where it lives | Test coverage |
|---|---------|----------------|---------------|
| 1 | Headless 65816 simulator | `libs/lib65816/{src/sim.c, src/sim_mem.c, include/lib65816_sim.h}` | Shipped; **ctest-gated** — `test_sim` + `test_sim_32` |
| 2 | In-source test framework (`TEST`/`TESTRUN`) | `apps/asmiigs/src/{directives.c, dir_control.c, dir_rosetta.c}` | Shipped; **no dedicated ctest** — fixtures `apps/asmiigs/tests/unit/37_rosetta_runtime_directives.asm` + `38_rosetta_runtime_assert_fail.asm` exist but are not wired into `ctest` |
| 3 | Debug-symbol export (`DEBUG_SYMBOLS`) | `apps/asmiigs/src/{debug_extensions.c, debug_info.c}` | Shipped (4 output formats); the emitters have **no dedicated ctest** — the separate `.debug_info` sidecar is gated by `asmiigs_debug_info_sidecar` |
| 4 | ProDOS MLI compatibility linter | `apps/asmiigs/src/mli_check.c` | Shipped; **ctest-gated** — `asmiigs_lint_off_no_lint_line` + `asmiigs_lint_on_flags_blockio` |

---

### 1. Headless 65816 Simulator (`lib65816_sim`)

#### Purpose

A minimal execution environment *within* the toolchain for:

- Running unit tests defined in assembly (`TEST` blocks).
- Cycle counting for `TIMING` regions.
- Logic verification without launching a full GUI emulator.

#### Architecture

The simulator is a module of `lib65816`, keeping the OMF/opcode core separate from
tool-specific logic.

**File layout (as shipped):**

- `libs/lib65816/src/sim.c` — step/run dispatcher, opcode execution, toolbox traps.
- `libs/lib65816/src/sim_mem.c` — sparse virtual-memory management.
- `libs/lib65816/include/lib65816_sim.h` — public API.

**Register state — `sim_regs_t` (as shipped):**

```c
typedef struct {
    uint32_t a;       /* Accumulator (C) - 32-bit to allow the ext32 mode */
    uint32_t x;       /* X index      - 32-bit for ext32 */
    uint32_t y;       /* Y index      - 32-bit for ext32 */
    uint32_t s;       /* Stack pointer - 32-bit for ext32 */
    uint16_t dp;      /* Direct page */
    uint8_t  dbr;     /* Data bank register */
    uint8_t  pbr;     /* Program bank register */
    uint16_t pc;      /* Program counter */
    uint8_t  p;       /* Status register (N V M X D I Z C) */
    bool     e;       /* Emulation-mode flag */
    bool     e32;     /* ext32 32-bit-register mode flag */
    bool     stopped; /* CPU stopped (WAI/STOP/limit reached) */
} sim_regs_t;
```

> **Divergence from the original sketch.** The initial design used a flat 16 MB
> `uint8_t *memory` block and 16-bit registers. The shipped model is a **sparse
> bank array** and **32-bit A/X/Y/S** to support the `ext32` register-width mode.
> The regs also absorbed the `stopped` flag that the sketch placed on the context.

**Simulator context — `sim_context_t` (as shipped):**

```c
typedef struct {
    sim_regs_t regs;

    /* Sparse memory: 65536 lazily-allocated 64 KB banks over a 4 GB space. */
    uint8_t   *banks[65536];

    /* Execution budget */
    uint64_t   cycles;
    uint64_t   cycle_limit;        /* 0 = unlimited */

    /* "Magic I/O" hook: return true to handle the access, false to fall through. */
    sim_mem_cb_t mem_hook;
    void        *user_data;

    /* Diagnostics: an unknown opcode stops the sim (no silent test passes). */
    uint8_t    unknown_opcode;
    uint32_t   unknown_opcode_pc;

    /* Toolbox trap: intercept JSL into bank $E1 and simulate RTL with A=0. */
    bool       trap_bank_e1;
    uint16_t   last_tool_call;
    uint32_t   toolbox_call_count;

    /* Output capture for Tier-2 TextTools stubs (WriteCString/WriteLine, ...). */
    char       captured_output[4096];
    uint32_t   captured_output_len;

    /* Bump allocators backing the NewHandle stub. */
    uint32_t   next_handle_addr;
    uint32_t   next_heap_addr;

    cpu_state_t cpu_state;         /* cached M/X flag state */
} sim_context_t;
```

**Memory model:** sparse — a 64 KB bank is allocated on first access, so trivial tests
touch only a few kilobytes. Reads from unmapped addresses return 0; writes allocate. The
`mem_hook` callback implements "Magic I/O" (e.g. trapping a write to `$E10000`).

**Public API (`lib65816_sim.h`):**

- Lifecycle — `lib65816_sim_create` / `_destroy` / `_reset`.
- Memory — `_write8`/`_read8`, `_write16`/`_read16`, `_write32`/`_read32`, `_load`.
- Execution — `_step` (one instruction, returns cycles) and `_run` (until `stopped` or
  `cycle_limit`, returns total cycles).
- Inspection — `_get_flag(ctx, flag_char)`.
- OMF bridge — `_load_omf` loads the first non-empty code segment and applies its
  single-segment (REL/cREL) relocations; intersegment (`cINTERSEG`) references are **not**
  resolved, so the OMF must be self-contained or already linked.

**Toolbox behaviour.** With `trap_bank_e1` set, a `JSL` into the bank-`$E1` dispatcher is
intercepted: the sim records the tool/tool-set from `X`, bumps `toolbox_call_count`, and
returns success (`A = 0`). Selected TextTools calls append their bytes to
`captured_output` so tests can assert on program output without a real toolbox shell.

---

### 2. In-Source Test Framework

**Status:** shipped. Directives live in `apps/asmiigs/src/directives.c`
(`TEST`/`ENDTEST`/`CHECK`/`ASSERT`/`TESTRUN`), with control-flow handling in
`dir_control.c` and the run/report path in `dir_rosetta.c`.

#### Directives

- `TEST "name"` … `ENDTEST` — delimit a test block. Emitted code is tagged so `TESTRUN`
  can locate each block's entry point.
- `ASSERT cond` — a register/value predicate. **Compile-time** in ordinary code; **runtime**
  inside a `TEST` block, where it emits a `COP #$AA` trap the simulator recognises as a
  failed assertion.
- `CHECK` — companion assertion predicate usable inside test blocks.
- `TESTRUN "output"` — assemble each `TEST` block, run it under the headless simulator, and
  report PASS/FAIL keyed on the `COP` trap signature.

#### Execution pipeline

```
 TEST blocks (source)
        │  asmiigs assembles each block to an in-memory buffer
        ▼
 lib65816_sim_create ──► lib65816_sim_load(code) ──► regs.pc = test entry
        │
        ▼
 lib65816_sim_run  ── executes until RTS/RTL, STOP, a COP trap, or cycle_limit
        │
        ├─ COP #$AA seen ─────────► record FAIL (assertion trap signature)
        └─ clean stop ───────────► record PASS
        │
        ▼
 TESTRUN prints the PASS/FAIL summary
```

#### Example

```asm
    TEST "Addition"
        LDA #$0001
        CLC
        ADC #$0001
        ASSERT A == #$0002      ; runtime inside a TEST block → COP #$AA on failure
        RTS
    ENDTEST

    TESTRUN "add.results"
```

---

### 3. Debug-Symbol Export (`DEBUG_SYMBOLS`)

**Status:** shipped. The `DEBUG_SYMBOLS` directive (aliases `DBGSYM`, `DEBUG`, `SYMBOLS`) selects an output
format and routes it to one of two emitters: the modern writer
`rosetta_ext_write_debug_symbols` in `apps/asmiigs/src/debug_extensions.c`, and the legacy
sidecar `write_gsbug` in `debug_info.c`. `asmiigs` already collects labels/equates; the JSON
and `RSY1` binary writers tag each symbol with its type (`code`/`data`, plus `equate` in the
binary format), while the MAME and GSBug writers emit only address and name. (Source-file and
line attribution is not carried by any of these four formats — it lives in a separate
`.debug_info` text sidecar, `debug_write_rosetta_sidecar` in `debug_info.c`.)

#### Supported format tokens

The directive accepts six tokens but produces **four distinct output formats**: `ROSETTA` is
an alias of `JSON` (both route to the `rosetta-debug-v1` writer) and `ORCA` is an alias of
`GSBUG` (both yield identical GSBug output). When no format token is given, the effective
default is the `JSON` writer.

| Format token | Emitter | Output |
|--------------|---------|--------|
| `JSON` (default) | `debug_extensions.c` | `rosetta-debug-v1` JSON object |
| `ROSETTA` | `debug_extensions.c` | alias of `JSON` — routes to the `rosetta-debug-v1` writer |
| `MAME` | `debug_extensions.c` | MAME debugger `.sym` label file (`ADDR NAME` lines) |
| `BINARY` | `debug_extensions.c` | Native `RSY1` binary format with type info (`DEBUG_FMT_ROSETTA`) |
| `GSBUG` | `debug_info.c` (`write_gsbug`) | Apple IIgs GSBug symbol file |
| `ORCA` | `debug_info.c` (`write_gsbug`) | alias of `GSBUG` — identical GSBug output |

> **Note.** The `debug_sym_format_t` enum in `debug_extensions.h` also declares
> `DEBUG_FMT_GSBUG` and `DEBUG_FMT_ORCA`, but `rosetta_ext_write_debug_symbols` has no case
> for them (they fall through to the binary default); the GSBug/ORCA path is served by
> `debug_info.c` instead. The `ROSETTA` token itself currently routes to the JSON writer —
> the `RSY1` binary format is reached via the `BINARY` token.

```
 asmiigs symbol table + breakpoints/watchpoints/tracepoints/timing/peripherals/emulate blocks
                              │
              ┌───────────────┴────────────────┐
   rosetta_ext_write_debug_symbols        debug_write_file / write_gsbug
        (debug_extensions.c)                    (debug_info.c)
     ┌──────────┬──────────┬──────────┐        ┌──────────────────────┐
    JSON       MAME      BINARY   ROSETTA→JSON    GSBUG / ORCA (alias)
 (v1 JSON) (.sym labels) (RSY1)                     (GSBug .sym file)
```

#### JSON schema (as emitted)

The `JSON` writer emits a single object tagged `"format": "rosetta-debug-v1"` with arrays
for `symbols`, `breakpoints`, `watchpoints`, `tracepoints`, `timing_regions`, `peripherals`,
and `emulate_blocks`. Each symbol object carries `name`, `address`, and `type`
(`"code"`/`"data"`):

```json
{
  "format": "rosetta-debug-v1",
  "symbols": [
    {"name": "START", "address": 8192, "type": "code"}
  ],
  "breakpoints": [],
  "watchpoints": [],
  "tracepoints": [],
  "timing_regions": [],
  "peripherals": [],
  "emulate_blocks": []
}
```

> The original sketch proposed a `{"version":"1.0","segments":[…]}` shape; the shipped
> writer uses the flat `rosetta-debug-v1` object above.

---

### 4. ProDOS MLI Compatibility Linter

**Status:** shipped. Database and lookup in `apps/asmiigs/src/mli_check.c`
(`apps/asmiigs/include/mli_check.h`), invoked from the code generator.

#### Purpose

Warn about ProDOS MLI calls that are dangerous or deprecated under GS/OS.

#### How it fires

The code generator inspects each emitted instruction; on a `JSR $BF00` in absolute mode
(`apps/asmiigs/src/codegen.c`) it reads the following command byte and looks it up:

```c
typedef enum { MLI_SAFE, MLI_WARNING, MLI_DANGEROUS, MLI_UNSUPPORTED } mli_status_t;
mli_status_t mli_check_command(uint8_t cmd, const char **name, const char **warning);
```

The table classifies each command and carries advisory text, e.g.:

- `$65 QUIT` → `MLI_WARNING` — "in GS/OS, use OSShutdown/QuitGS instead."
- `$80 READ_BLOCK` / `$81 WRITE_BLOCK` → `MLI_DANGEROUS` — direct block access bypasses the
  GS/OS FST drivers.
- `$C0 CREATE` … `$CF GET_MARK` (file management / I/O) → `MLI_SAFE`.

An unknown command byte yields `MLI_UNSUPPORTED`. `MLI_WARNING`/`MLI_DANGEROUS` results are
surfaced as assembler diagnostics.

> The shipped classifier uses the `mli_status_t` enum above rather than the original
> `int level` field, and keys off `codegen`'s instruction stream rather than a raw
> source-token scan.

---

### Implementation history

The features shipped roughly in the planned order:

1. **Simulator foundation** — `sim_regs_t`/`sim_context_t`, opcode execution, cycle table;
   self-tests in `test_sim.c` (16-bit) and `test_sim_32.c` (`ext32`).
2. **Assembler integration** — `TEST`/`TESTRUN`/`ASSERT`/`CHECK` wired to the simulator via
   the `COP #$AA` trap; `TIMING` regions use the cycle counter.
3. **Debug + MLI** — the `debug_extensions.c` writers (JSON/MAME/binary) plus the
   `debug_info.c` GSBug emitter (four output formats total) and the `mli_check.c` table.

The forward-looking debug work continues in `DEBUG_ROADMAP.md`.

---

## Package Manager Design (`pkgiigs`)

**Last reviewed:** July 14, 2026 · **Status:** aspirational — **not built by default.**

`pkgiigs` is a design for a decentralized package manager for the Apple IIgs ecosystem,
aimed at sharing macros, libraries, and toolsets. Per `../../CMakeLists.txt`, `pkgiigs`
(like `testiigs`) is **not compiled by default**; its intended job is covered today by
ad-hoc local workflows, and there is no `rosetta pkg` sub-command in the shipped
`rosetta-cli` wrapper. This section captures the intended design for when the tool is
built out; nothing below is guaranteed to be wired up in the current binaries.

### Intended workflow

- `pkgiigs init` — create a minimal `rosetta.yaml`.
- `pkgiigs install [path]` — install a local package's exports into `rosetta_packages/`.
- Registry resolution and dependency fetching are planned.

### Package format (`rosetta.yaml`)

Each package carries a manifest in its root:

```yaml
name: my-library
version: 1.0.0
description: "Useful macros for IIgs"
license: MIT
repository: "https://github.com/user/my-library"

## Exported files (copied to the include path)
exports:
  - include/my_macros.asm
  - lib/my_code.lib

## Dependencies (other packages)
dependencies:
  std-math: "^1.2.0"
  toolbox-extras: ">=2.0"
```

### Registry (planned)

A simple JSON index hosted on GitHub (or a configurable URL), e.g.
`https://raw.githubusercontent.com/rosetta-iigs/registry/main/index.json`:

```json
{
  "packages": {
    "my-library": {
      "versions": {
        "1.0.0": {
          "url": "https://github.com/user/my-library/archive/refs/tags/v1.0.0.zip",
          "hash": "sha256:..."
        }
      }
    }
  }
}
```

### Directory layout & assembler integration

Installed packages go into `rosetta_packages/` at the project root, which the assembler
adds to its include search path. Two options were considered for wiring the search path:

1. The user passes `-I rosetta_packages` explicitly.
2. A `rosetta build` wrapper adds it automatically.

Option 2 (implicit via the CLI wrapper) is the preferred design.
