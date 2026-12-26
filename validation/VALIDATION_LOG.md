# Rosetta Validation Log

> **SUPERSEDED, 2026-08-28.** This document records an early validation campaign and its
> status line below has not been true for some time. It is retained because the
> per-tool observations are still useful history, not because it describes the current
> state.
>
> For current status see [`../docs/STATUS.md`](../docs/STATUS.md); for the current defect
> list see
> `../docs/internal/AUDIT_2026-08-28_LEDGER.md`.
> The "THOUGHT EXPERIMENT - functional but unproven" framing below directly contradicts the
> Trust Level sections in `CLAUDE.md` and `AGENTS.md`, which now separate what is proven by
> execution against an oracle from what is self-consistency, syntax proof, or unproven. That
> four-way split is the honest successor to this line.

**Purpose**: Track bugs, discrepancies, and verification status discovered during real-world validation against Apple IIGS ROM4 source code and binaries.

**Status (historical)**: Rosetta is a THOUGHT EXPERIMENT - functional but unproven. All outputs must be validated against ground truth sources.

---

## Ground Truth Sources

These were local to the machine on which the campaign ran. The absolute paths have been
replaced with a description of the class of input, because a tracked document should not
carry one developer's filesystem layout — a reader cannot use the path and it leaks nothing
useful. None of these inputs is part of this repository.

| Source | What it is | Trust Level |
|--------|-----------|-------------|
| Original Apple Source | A local copy of the GS/OS 6.0.1 source distribution | Authoritative |
| ROM4 Binary | A local dump of the Apple IIgs ROM 4 ("Mark Twain") firmware | Authoritative |
| Apple Documentation | Local PDFs of the period Apple reference manuals | Authoritative |

---

## Validation Status by Tool

### Prior Validation (before ROM4 work)
- GS/OS source code - partial validation completed
- Synthetic test materials - tested

### ROM4 Validation Status

| Tool | Tested Against | Status | Notes |
|------|----------------|--------|-------|
| asmiigs | ROM4 GSFirmware source | **IN PROGRESS** | ATALK C7XX produces byte-identical output |
| linkiigs | ROM4 build process | NOT STARTED | |
| deasmiigs | ROM4 binary | NOT STARTED | |
| reziigs | Resource files | NOT STARTED | |

---

## Issue Log

### Template
```
### [ISSUE-NNN] Brief Description
- **Tool**: asmiigs / linkiigs / deasmiigs / reziigs
- **Category**: Syntax / Logic / Mechanics / Edge Case
- **Severity**: Blocker / Major / Minor / Enhancement
- **Source File**: (file that exposed the bug)
- **Status**: Open / Fixed / Won't Fix
- **Description**:
- **Expected**:
- **Actual**:
- **Repro**:
- **Fix**:
```

---

## Open Issues

### [ISSUE-008] cciigs struct pass/return-by-value ABI incomplete (Phase 4)
- **Tool**: cciigs
- **Category**: Logic / Edge Case
- **Severity**: Major
- **Source File**: surfaced by execution probes during the 2026-06 debugging iteration
- **Status**: Open (known-incomplete ABI; `sema.c` already flags it — "Phase 4 — byref-struct ABI is incomplete")
- **Description**: Returning a struct/union by value does not work. The
  assignment form (`q = mk();`) fails to compile with the misleading error
  "expression is not an lvalue" (the struct-assign path calls `emit_lvalue`
  on the RHS, but a call result is an rvalue). The initializer form
  (`struct pt q = mk();`) compiles but silently produces a wrong result
  (e.g. all-zero) — a silent miscompilation. Pass-by-value of structs >4
  bytes is likewise flagged incomplete (warning on `cc_is_byref_struct`).
- **Expected**: `struct pt mk(int a){…} struct pt q = mk(5);` yields the
  returned struct; `q = mk(5);` likewise.
- **Actual**: init form returns garbage (0); assign form is a compile error.
- **Repro**: `struct pt{int x,y;}; struct pt mk(int a){struct pt p;p.x=a;p.y=a+1;return p;} int main(void){struct pt q=mk(5); print_int(q.x+q.y);}` → prints 0, not 11.
- **Fix**: Complete the byref-struct return ABI (hidden-pointer / return-buffer
  convention) on both the call/return side and the assignment/init consumers;
  until then, struct return-by-value should at minimum fail loudly (the init
  form's silent miscompilation is the worst case). NOT a debugging-pass fix —
  tracked as deferred ABI work. Workaround: return via an out-pointer
  (`void mk(struct pt *out)`), which works (see exec probes).

### [ISSUE-006] Serial driver still exceeds final FILLTO target
- **Tool**: asmiigs
- **Category**: Mechanics / Syntax
- **Severity**: Major
- **Source File**: `docs/source/IIGS.601.SRC_ORIGINAL/GSFirmware/Serial/SERIAL.aii`
- **Status**: Open
- **Description**:
  The Serial driver remains a tolerated M1b failure, not a byte-diff-ready
  module. After fixing absolute-equate branch-relaxation corruption, the final
  `FillTo $1000` overflow is 358 bytes.
- **Expected**:
  Serial emits within the fixed CN00-size budget, or carries a documented
  process-equivalence record explaining why it cannot.
- **Actual**:
  The ratchet now passes with a 375-byte budget, but the module still overflows
  by 358 bytes.
- **Repro**:
  `ctest -C Release -R asmiigs_m1b_serial_fillto_budget --output-on-failure`
- **Fix**:
  Continue branch-size and layout work, then lower the ratchet as real bytes are
  reclaimed.

### [ISSUE-004] Differential harness can be green without real OpenGSOS behavior
- **Tool**: validation harness
- **Category**: Mechanics / Logic
- **Severity**: Major
- **Source File**: `scripts/differential/run_all.py`, `scripts/differential/emulator.py`
- **Status**: **PARTIAL FIX** (2026-04-23) — proof-level accounting wired; real-scenario population pending
- **Description**:
  The differential harness currently reports success for two scenarios: one
  infrastructure self-test and one testrom byte-diff ratchet. Emulator-backed
  behavior paths are stub/skippable, and a green result does not imply a real
  GS/OS module booted or behaved correctly.
- **Expected**:
  OpenGSOS gates should require a minimum count of non-skipped real scenarios
  and distinguish infrastructure pass, skipped pass, byte-diff pass, and
  behavioral pass.
- **Actual**:
  `scripts/differential/run_all.py --verbose` reports 2/2 passing, but no real
  GS/OS behavioral scenario executes.
- **Repro**:
  `python scripts\differential\run_all.py --verbose`
- **Fix**:
  Added `ProofLevel` enum to `scripts/differential/scenario.py` with values
  `infrastructure / ratchet / byte-diff / process-equiv / behavioral`
  matching the manifest's proof-level taxonomy.  Every `Scenario` now
  carries a `proof_level` attribute.  `run_all.py` prints a per-level
  breakdown after every run (e.g. "infrastructure pass=1, ratchet pass=1")
  and supports `--require-proofs LEVEL=N` to fail when a required level
  lacks N non-skipped passes.  Example:

      python scripts/differential/run_all.py \
          --require-proofs byte-diff=1 --require-proofs behavioral=1

  fails today with the shortfall message and exit 3, making it explicit
  that a green 2/2 result does NOT satisfy OpenGSOS-grade requirements.
  Added `differential_harness_requires_proofs` to CTest as a harness
  contract: it expects exit 3 plus the byte-diff and behavioral shortfall
  messages, so this guard cannot silently regress.

  Current labels:
  - `harness_self_test` → infrastructure
  - `m1a_testrom_shipped_vs_rebuilt` → ratchet (within-budget, not
    strict byte-diff because the fixture has a source/binary divergence)

  **Still pending**: grow the scenario set to include process-equiv /
  byte-diff / behavioral-level scenarios for real GS/OS modules.  The
  proof-level accounting is the gate; the actual coverage is the work
  that gate measures against.

---

## Closed Issues

### [ISSUE-007] Negative proof-count requirements disable OpenGSOS proof gate
- **Tool**: validation harness
- **Category**: Mechanics / Logic
- **Severity**: Minor
- **Source File**: `scripts/differential/run_all.py`, `scripts/differential/scenario.py`, `scripts/differential/run_require_proofs_check.cmake`
- **Status**: **FIXED** (2026-04-24)
- **Description**:
  `run_all.py --require-proofs byte-diff=-1` accepted the negative
  requirement and exited 0 because every actual pass count is greater than
  `-1`. A typo or automation bug could therefore silently weaken the
  OpenGSOS-grade proof inventory gate.
- **Expected**:
  Proof-count requirements reject negative values as parse errors.
- **Actual**:
  Negative values were treated as satisfiable requirements.
- **Repro**:
  `python scripts/differential/run_all.py --require-proofs byte-diff=-1`
- **Fix**:
  `run_all.py` now rejects negative proof counts with exit 2. Scenario
  construction also validates proof-level invariants so future ratchet
  scenarios cannot be mislabeled as strict byte-diff proof, behavioral
  proof must use the emulator-boot method, and negative diff budgets are
  rejected.
- **Verification**:
  `differential_harness_requires_proofs` now covers the negative-count
  parse path in addition to the missing-proof-level exit-3 path.

### [ISSUE-005] OpenGSOS source-count taxonomy is inconsistent
- **Tool**: validation / documentation
- **Category**: Mechanics
- **Severity**: Major
- **Source File**: `docs/source/IIGS.601.SRC_ORIGINAL`, `docs/source/annotated/COVERAGE_INDEX.md`, `docs/FILE_LOCATION_MAP.md`, `ROADMAP.md`, `docs/design/OPENGSOS_CHARTER.md`, `docs/design/CLOSED_LOOP_METHODOLOGY.md`, `docs/design/RELEASE_TAGGING.md`, `docs/internal/DOCUMENTATION_ROADMAP.md`, `CLAUDE.md`, `AGENTS.md`
- **Status**: **FIXED** (2026-04-23) — manifest authored + referencing docs reconciled
- **Description**:
  Active docs and gates used several counts for the target corpus: 555, 557,
  1414, and 1415. These described different scopes, but no manifest defined
  the boundaries.
- **Expected**:
  One OpenGSOS manifest separates validation targets, support files, generated
  files, and archival/non-target files.
- **Actual**:
  Completion claims could not be audited against a single target set.
- **Fix**:
  Authored `docs/design/OPENGSOS_MANIFEST.md` with 8-category taxonomy
  (A. assembly validation targets 557, B. sub-include ~186, C. resources 65,
  D. C source 57, E. Pascal 54, F. build scripts 38, G. pre-built 23,
  H. other 435; total 1415).  Reconciles all legacy counts.  Defines
  proof-level labels (syntax/ratchet/byte-diff/process-equiv/behavioral/
  annotation) and catalogs current gate inventory per label.

  Referencing docs updated:
  - `docs/STATUS.md` — added manifest link + validation-scope disclaimer.
  - `ROADMAP.md` — long-horizon target and near-ready gate now
    reference the manifest and use 557 in place of 555.
  - `docs/source/annotated/COVERAGE_INDEX.md` — corrected 1414 → 1415
    total with category-A denominator note.
  - `docs/FILE_LOCATION_MAP.md` — points at the manifest for the
    authoritative taxonomy; clarifies that the 557 category-A set is
    the annotation target.
  - `docs/design/OPENGSOS_CHARTER.md`,
    `docs/design/CLOSED_LOOP_METHODOLOGY.md`,
    `docs/design/RELEASE_TAGGING.md`, and
    `docs/internal/DOCUMENTATION_ROADMAP.md` — remaining active 555-file
    denominator language replaced with manifest/category-A language, and
    full-tree 1,415-file documentation language qualified so it cannot be
    mistaken for the current validation denominator.
  - `CLAUDE.md` and `AGENTS.md` — agent-instruction mirrors updated so
    new sessions read the manifest/category-A scope before acting.

  Active docs now route completion claims through a single
  vocabulary.  The closed-issue marker reflects taxonomy reconciliation
  only; actual coverage of category-A modules remains 0 per the
  honest state captured in the manifest's "What 'OpenGSOS validated'
  would require" section.
- **Verification**:
  `docs/design/OPENGSOS_MANIFEST.md` is the single source of truth
  for source taxonomy.  CTest 85/85 pass across the doc updates
  (purely textual changes).

### [ISSUE-003] Branch relaxation shifted absolute low-address EQU constants
- **Tool**: asmiigs
- **Category**: Logic
- **Severity**: Major
- **Source File**: `apps/asmiigs/src/codegen.c`, `apps/asmiigs/src/dir_symbol.c`
- **Status**: **FIXED** (2026-04-23)
- **Description**:
  Branch relaxation treated any small numeric `SYM_EQUATE` inside a broad code
  range as code-derived and shifted it after earlier branches tightened. This
  corrupted absolute constants such as `EQU $0100` when the source origin was
  low enough.
- **Expected**:
  Numeric `EQU` constants remain fixed. Only labels and relocatable equates in
  the current segment shift after branch relaxation.
- **Actual**:
  A relaxed fixture emitted `$00FF` for an `EQU $0100` constant.
- **Repro**:
  Assemble and link a source containing `BRA target`, `absval EQU $0100`, and
  `DC I2'absval'` with `--relax-branches`.
- **Fix**:
  `codegen_shift_symbol_cb` now honors `SYMF_ABSOLUTE` for all symbol types
  before applying the equate code-range fallback. `EQU` and `GEQU` preserve
  segment metadata for relocatable expressions.
- **Verification**:
  Added `asmiigs_relax_branches_absolute_equate`, which checks the linked
  relaxed bytes exactly. Full CTest passes 85/85 after the proof-requirement
  harness contract was added.

### [ISSUE-002] Macro suffix pattern not passing arguments correctly
- **Tool**: asmiigs
- **Category**: Macros
- **Severity**: Blocker
- **Source File**: `GSFirmware/Serial/port1.aii` (also port2.aii)
- **Status**: **FIXED** (2026-01-25)
- **Description**:
  Macros defined with suffix patterns like `MACRO OPCODE.&mod &opc` were not receiving arguments correctly. Required multiple fixes.

- **Root Cause**: Three issues:
  1. Suffix pattern (`.&mod`) was treated as part of params string, not extracted separately
  2. Suffix param wasn't prepended to regular params for proper argument mapping
  3. String functions `&UC` and `&TRIM` were not implemented in macro preprocessor

- **Fixes Applied**:
  1. `assembler.c`: Extract `.&mod` suffix pattern from macro definition
  2. `assembler.c`: Prepend suffix param to params list and pass suffix value in invocation
  3. `macros.c`: Added `suffix_param` and `has_suffix` fields to `macro_def_t`
  4. `macro_preproc.c`: Implemented `&UC()`, `&LC()`, and `&TRIM()` string functions

- **Verification**:
  - Serial port1.aii now correctly emits `DC.B $90` for `OPCODE BCC`
  - First 35 bytes of C1XX match ROM4 exactly
  - Remaining differences are IMPORT/EXPORT references (need linker)

### [ISSUE-001] FillTo directive does not advance program counter
- **Tool**: asmiigs
- **Category**: Mechanics
- **Severity**: Blocker
- **Source File**: `GSFirmware/ATALK/Port7.aii`
- **Status**: **FIXED** (2026-01-25)
- **Description**:
  The `FillTo` directive should emit padding bytes and advance the program counter to the target address. Instead, it appeared to have no effect on PC advancement, causing subsequent code to be placed at the wrong addresses.

- **Root Cause**:
  The FillTo directive implementation existed in `asmiigs/src/dir_disabled.c` but was wrapped in `#if 0` - not compiled.
  The directive name was registered in the lookup table but fell through to no-op.

- **Fix Applied**:
  1. Added `case DIR_FILL:` and `case DIR_FILLTO:` to the routing switch in `directives.c:568-570`
  2. Implemented FILL and FILLTO handlers in `dir_data.c` (before the default case)
  3. Both directives now properly emit fill bytes and advance PC

- **Verification**:
  - Assembled Port7.aii with fixed asmiigs
  - Generated C7XX segment (256 bytes) is **BYTE-FOR-BYTE IDENTICAL** to ROM4 at $FFC700
  - Generated ATPATCH segment (`5C 0C 00 FE`) matches ROM4 at $FF1C06

---

## Validation Test Cases

### Completed Tests

1. **ATALK Port7.aii Assembly** (2026-01-25)
   - **Result**: **SUCCESS** - byte-for-byte match with ROM4
   - **C7XX Segment**: 256 bytes at $FFC700 - IDENTICAL
   - **ATPATCH Segment**: 4 bytes at $FF1C06 - IDENTICAL
   - **Test Location**: `romiigs/test_data/atalk_validation/`
   - **Note**: Required FillTo bug fix (ISSUE-001) to achieve match

2. **Serial driver Assembly** (2026-01-25)
   - **Result**: **PARTIAL SUCCESS** - non-relocated bytes match
   - **C1XX Segment**: First 35 bytes match ROM4 exactly
   - **Remaining**: IMPORT/EXPORT references show as zeros (need linker)
   - **Test Location**: `romiigs/test_data/serial_validation/`
   - **Fixes Required**: ISSUE-002 (suffix macros), bank-relative FillTo, &UC/&TRIM

### Planned Tests

1. **Assemble Firmware.Equates.aii**
   - Compare symbol table output to original
   - Verify all EQU values match

2. **Assemble Serial driver**
   - Compare binary output to ROM4 bytes at $FF0000
   - Check for byte-identical match

3. **Assemble SmartPort driver**
   - Verify jump table at $FF5600 matches ROM
   - Check slot ROM pages at $FFC5xx, $FFC6xx

4. **Full ROM4 Bank $FF build**
   - Assemble all components
   - Link with correct origins
   - Compare to extracted ROM4 bank

---

## Rosetta Development History

Understanding where gaps may exist:

**Version 1**: Built by reverse-engineering APW/MPW/ORCA syntax through parsing the ENTIRE IIGS.601.SRC tree - including GS.OS, GSFirmware, GSToolbox, and all other subdirectories. The monolithic parser was validated against all of this source material.

**Version 2**: Port of v1 to modular architecture, attempting to fill feature gaps discovered during v1 usage. More structured codebase, but the modularization process may have introduced regressions.

**Implication for ROM4 validation**: The syntax and patterns ARE known to Rosetta (v1 parsed them). The risk is:
- **Regressions from v1→v2 port**: Something that worked in monolithic parser may be broken in modular version
- **Incomplete modularization**: Edge cases that v1 handled implicitly might not have been explicitly ported
- **Module interaction bugs**: Features that worked in isolation may fail when modules interact

Watch for cases where "this should work" (v1 handled it) but doesn't (v2 regression).

---

## Notes

- When a discrepancy is found, FIRST verify our annotated source matches original Apple source
- Then verify the ROM binary matches expected structure
- Only then attribute bug to Rosetta toolchain
- Document ALL assumptions and findings
- Pay special attention to syntax/directives not common in GS/OS toolbox code
