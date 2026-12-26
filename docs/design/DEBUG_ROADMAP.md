# Rosetta Debug-Iteration Roadmap

**Status**: living design doc — the plan from "100% parse coverage" to "fully
debugged." Reconciled against the tree on 2026-07-14.

**Version context**: `3.0.0` is the canonical toolchain version
(`CMakeLists.txt` `VERSION 3.0.0`, `platform/include/rosetta_version.h`). "v3"
was the *internal name* for this third public-prep rebuild; it ships publicly as
`3.0.0` (the major bump marks the reorg + first public release). Any further
launch-version bump is owner-gated.

**Purpose**: define the path from "100% parse coverage" to "fully debugged" —
byte-identical output, runtime-verified execution, and no known silent
failure modes.

**Headline gate**: a clean `cmake -B build -G Ninja` + `ctest -N` registers
**201 registered, 201 passing** (measured 2026-08-29, serial). Two of them are the GS/OS + ORCA source-corpus gates, which need licensed trees this repository cannot ship: without `GSOS_SRC` and `ORCA_AINCLUDE` they exit 77 and CTest records `Skipped`, so a green run on a bare checkout says nothing about them. See *What the test suite actually reports* in `CLAUDE.md` for the qualifications behind the bare number. A handful skip gracefully when their
optional, licensing-restricted fixtures are absent (fuzz corpus, disk-title
fixtures, the GS/OS-source corpus, Apple reference binaries), so the public
number on a fresh checkout is still 201/201. `asmiigs_determinism` (#6) is a
`-j` parallel flake; the suite is authoritative **serial**, which is what CI
runs.

## Context

The Rosetta toolchain has reached syntax/parse-coverage saturation. The table
below records each front-end's *honest* state, not just its parse gate:

| Tool | Front-end gate | Honest state |
|---|---|---|
| asmiigs | invalid/valid-opcode teeth (#57–#79), determinism (#1–#9), branch-relaxation, debug-info sidecar | Mature, validated; the locally-supplied GS/OS 6.0.1 source corpus assembles with ~2 warnings under the `asmiigs_corpus_gsos_601` gate |
| reziigs | lexer/types/parser/encoder/output (#105–#109) | Parse good; user-declared resource types still emit **placeholder** byte values (`$FFF0..` range) pending the #68 struct-width resolver arm |
| cciigs | scanner/preproc/parser/codegen (#19–#22) + `cciigs_e2e` (~191, #51) | Parse good; **owned** `iigs/*.h` headers ship in `apps/cciigs/include/iigs/` (generated from `data/sigdb.tsv`); byte fidelity is exercised through the differential harness |
| pciigs | scanner/parser/codegen (#53–#55) + `pciigs_e2e` (201, #56) | Parse good; large-frame codegen (Iteration 3) **landed** — offsets > 255 now emit correct indirect-indexed code |
| linkiigs | regression + determinism (#12, #10, #85–#89) | Self-deterministic; cross-toolchain link fidelity vs the reference linker is Iteration 6 |
| deasmiigs | 10/10 CIDAR stress binaries at 5/5 | Strong; round-trip (disassemble → reassemble → byte-compare) is enforced byte-exact by the CIDAR regression gate (#102, `compare_exact` default on) on its fixtures |

> **Corpus provenance note.** Parse-coverage saturation was measured against a
> locally-supplied GS/OS 6.0.1 source corpus. Per licensing, that corpus is
> **not distributed** with the repository — the `asmiigs_corpus_gsos_601`
> CTest entry skips gracefully when it is absent, and `validation/README.md`
> documents where to place a local copy. The public gate never depends on it.

Beyond parse coverage, the validation dimensions currently score:

- Byte/process-identical output: **1 populated public leg** (asmiigs +
  linkiigs self-determinism); Apple-reference legs gated on local material.
- Evidence-gated divergence: framework exists (D2 manifests + the
  `scripts/differential/` proof-level ladder); asmiigs self-determinism carries
  the first zero-divergence manifest.
- Annotation maturity: pass-2 pipeline specified
  (`docs/design/PASS2_ANNOTATION_SCHEMA.md`); no annotation modules are
  populated in the public tree yet.
- No-regression fixtures: exist for asmiigs, linkiigs, libdisk/diskiigs, LSP.
- Annotations-as-validation: not yet operationalized.

Parse coverage is necessary but not sufficient. A tool that parses 100%
of inputs can still produce wrong output. This roadmap is the plan for
closing that gap.

## Foundational design decisions

### D1. `.sym` format extensibility

**Decision**: forward-compat via ignore-unknown-directives. No explicit
version marker.

The existing reader dispatches on line prefix (`PROC;`, `FUNC;`, ...) and
skips anything it doesn't recognize. New directives (`TYPE;`, `REC;`,
`ENUM;`) added in Iteration 2 are therefore backward-compatible by
construction.

Proposed new directives (added in Iteration 2):

```
TYPE;<name>;scalar;<size>
TYPE;<name>;pointer;<base_type>
TYPE;<name>;array;<element_type>;<count>
REC;<name>;<field1>:<type>:<offset>;<field2>:<type>:<offset>;...
ENUM;<name>;<const1>;<const2>;...
```

If a genuinely incompatible change ever ships, rename the file extension
(`.sym2`) rather than versioning inside the file.

### D2. Byte-diff acceptable-divergences manifests

**Decision**: YAML manifest per scenario, flat list of ranges + evidence.
Three match modes.

Every divergence between Rosetta-generated output and a reference
is a first-class entry requiring divergence evidence. Ad-hoc "timestamps
differ" hand-waving is not acceptable.

The first populated manifest is
`validation/scenarios/asmiigs_self_determinism.yaml` — a **zero-divergence**
scenario asserting that asmiigs produces byte-identical OMF when run twice on
the same source (nine runtime/fixture sources). Self-determinism is the
minimum viable byte-diff proof: it forecloses timestamp drift, randomized
allocation order, and uninitialized-memory leakage without needing any
external reference.

Format (`validation/scenarios/<name>.yaml`):

```yaml
scenario: asmiigs_self_determinism
description: Run asmiigs twice on stdlib/runtime/rt.s; outputs must match.
tool: asmiigs
inputs:
  - stdlib/runtime/rt.s
  - stdlib/runtime/crt0.s
  - stdlib/runtime/rt_fixed.s
divergences: []          # self-determinism has zero expected divergences
```

A reference-comparison scenario (against a **locally-supplied**, non-distributed
reference binary) reuses the same schema with a populated `divergences:` list:

```yaml
scenario: <driver>_byte_diff
description: <driver> — asmiigs/linkiigs vs a locally-supplied reference OMF
reference: ${REFERENCE}          # user-supplied path; not shipped
generated: ${CMAKE_BINARY_DIR}/<driver>.omf
divergences:
  - range: [0x00, 0x03]
    kind: version
    reason: OMF v2.1 vs v2.2 header bytes
    evidence: <link to a checked-in rationale doc>
  - range: [0xA4, 0xA7]
    kind: timestamp
    match: any          # bytes ignored entirely
  - record: GENERATE
    offset: 0x0C
    kind: build-tool-string
    match_regex: "^(<ref-tool>|asmiigs) v[0-9]+"
```

Match modes:

- `any` — bytes in range unconstrained
- `match_regex` — regex must apply to both sides
- _(omitted)_ — bytes must match exactly

Strict by default: any divergence not covered by a manifest entry fails
the gate.

### D3. Emulator tier strategy

**Decision**: three tiers, implemented in order. Each tier is a separate
iteration; don't try to build Tier 3 first.

| Tier | Scope | Use case | Setup cost |
|---|---|---|---|
| **T1: Direct execution** | CPU + RAM + trapped toolbox/GS-OS vectors | Unit tests for compiler correctness | ~1 session |
| **T2: Minimal shell** | T1 + faithful GSOS/MiscTool/Memory/QuickDraw subset | Integration: real GS/OS calls | 3–5 sessions |
| **T3: Full OS boot** | `runiigs` → GSplus/KEGS/MAME + a GS/OS disk image | End-to-end: boot the rebuilt Finder | Significant — pairs with the full-OS-build milestone |

T1 validates ~80% of compiler correctness (arithmetic, control flow,
stack frames, calling convention) at ~1% of the complexity. T2 becomes
useful when we need to see `writeln` actually produce output. T3 launches
through `runiigs` (emulator launcher; auto-detects GSplus/KEGS/MAME) and
pairs with the first full-OS-build milestone.

T1 realization (as built — see Iteration 7):

- Reuses `lib65816`'s CPU/simulator (`libs/lib65816/src/sim.c`).
- A tool-call trap handler: when PC hits `JSL $E10000` (toolbox) or
  `JSL $E100A8` (GS/OS dispatcher), the call is logged and returned with
  `_toolErr = 0`; `QuitGS $2029` stops the sim cleanly.
- Test harnesses live in-tree, **not** under `validation/exec/`:
  - `libs/lib65816/tests/test_exec_harness.c` (`test_exec_harness`, #39) —
    hand-assembled opcode/frame coverage.
  - `libs/lib65816/tests/test_exec_omf_bridge.c` (`test_exec_omf_bridge`, #13) —
    the full `.s → .omf → sim → run → assert` pipeline, with fixtures
    pre-assembled by asmiigs via CMake.

### D4. Fuzz crashes → permanent fixtures, always

**Decision**: every crash becomes a regression fixture. No exceptions.

The cost of a fixture is ~5 minutes. The value compounds forever. The
`type_pool` crash would have silently re-appeared in a future refactor
without a fixture test.

Current seed: `fuzz_smoke` (#11) and `lsp_fuzz` (#112) run in the gate today;
the campaign-scale fuzzing of Iteration 8 extends them. `validation/CRASHES.md`
and `validation/fixtures/<tool>/` are **established on the first real crash**
per the workflow below (they do not yet exist in the public tree).

Workflow:

1. **Minimize** input (`afl-tmin` or manual bisection)
2. **Diagnose** root cause (one sentence)
3. **Fix**
4. **Commit** fix + minimized input as fixture
5. **Log** in `validation/CRASHES.md`:

   ```
   ## 2026-04-24 pciigs type_pool exhaustion
   - **Input**: validation/fixtures/pciigs/crash_001_pool_exhaust.p
   - **Cause**: pc_type_alloc returned NULL after >500 symbol imports
   - **Fix**: <commit> (pool 512 → 4096)
   - **Test**: pciigs_fixture_crash_001
   ```

Planned directory structure:

```
validation/
  CRASHES.md                                      index (on first crash)
  fixtures/
    pciigs/
      crash_001_pool_exhaust.p                    minimized repro
      crash_001_pool_exhaust.expected             "parses clean"
    cciigs/
    reziigs/
    asmiigs/
```

Each fixture gets a CTest entry; gate fails if any fixture regresses.

## Iteration plan

Ten iterations; sequencing matters. Iteration 1 is foundational and
unblocks everything else. Iterations 8–10 run in parallel with the
critical path. Iteration 3 has **landed**; Iterations 5 and 7 are
partially populated (see below).

### Iteration 1: silent-failure audit

**Focus**: defensible modernization, no-regression.

Inventory every `*_alloc` / `malloc` / `realloc` / `calloc` callsite
across pciigs, cciigs, reziigs, asmiigs. For each: (a) handled,
(b) fixed, or (c) documented invariant.

Known-suspicious fixed-size pools:

- pciigs `type_pool[4096]` — bumped from 512
- pciigs `tab->symbols[PC_MAX_SYMBOLS=1024]`
- pciigs stack arrays: `names[32]`, `field_names[64]`, `vf_names[64]`
- cciigs/reziigs `opts->include_paths[32]`
- asmiigs macro parameter stacks

Related hardening already in the gate: `test_omf_reader_hardening` (#29),
`test_super_reloc_overflow` (#28), `test_omf_writer_overflow` (#44),
`test_faillout` / `faillout_e2e` (#32, #81), and the `check-size`
layout-overflow guards (#66–#67).

**Outcome**: written inventory + fixes; any remaining fixed-size array has
a documented evidence-based upper bound.

### Iteration 2: intra-corpus `.sym` pre-build + TYPE/REC serialization

**Focus**: parse completeness.

Two changes:

1. Extend `run_generic_corpus.cmake` with optional `PREBUILD_SYM_DIR`.
   When set, before testing, iterate the corpus three times compiling
   each `.p/.pii` into that dir. Use a stamp file for caching.

2. Extend pciigs `write_sym_file` to serialize TYPE / REC / ENUM
   directives per D1 format. Reader must consume them.

**Outcome**: ~30 corpus-internal `uses` warnings drop to near-zero.
Forcing the imports may surface hidden bugs previously masked.

### Iteration 3: pciigs large-frame codegen — LANDED

**Focus**: parse completeness, defensible modernization.

The "codegen degraded" warning for frames/locals beyond the 255-byte
direct-page window has been replaced with correct runtime code. `libcg`
reserves a 24-bit frame self-pointer at DP `$0C-$0E` (`CG_DP_FP`) and
emits DP-indirect-long-indexed access for offsets > 255
(`libs/libcg/src/gen.c` — the `PC_ENT` prologue plus the `PC_LOP` /
`emit_local_load_word` paths):

```
; Prologue (large frame — after PHD/TCD sets DP = frame base):
TDC                  ; A = current DP (frame base)
STA $0C              ; DP $0C-$0D = frame self-pointer (low 16 bits)
STZ $0E              ; DP $0E = bank byte 0 → full 24-bit pointer into bank 0

; Local/param access at offset N > 255:
LDY #N               ; Y is 16-bit in native mode
LDA [$0C],Y          ; DP-indirect-LONG-indexed; resolves in bank 0 regardless of DBR
```

Params beyond the limit take the same treatment: `PC_LOP` loads params
DP-relative (it deliberately moved off fragile `n,S` stack-relative
addressing) and routes offsets > 255 through the same
`emit_local_load_word` self-pointer path.

**Outcome achieved**: string-returning and large-record procedures
(the CDEVMgr / GSCalcNDA / MediaCtlUNIT class of cases) now produce
correct runtime code; the frame-too-large warning is gone.

### Iteration 4: pciigs ABI compatibility check

**Focus**: parse completeness, ABI fidelity.

Confirm pciigs' calling convention byte-for-byte matches the reference
Pascal ABI. Scenarios:

- Value int/long/real param
- VAR ptr param
- Nested procedure (static link)
- Function returning scalar / string / record
- TOOL / PRODOS directive binding

For each: generate with pciigs, compare to a **locally-supplied**
reference build (not distributed). Documented divergences per D2 manifest.

### Iteration 5: byte-diff gate

**Focus**: byte-diff fidelity.

**Populated public leg — self-determinism (green).**
`asmiigs_determinism_*` (#1–#9, nine sources) plus
`linkiigs_determinism_minimal` (#10) prove the toolchain is reproducible
against *itself* — byte-identical OMF across repeated runs. This is the
precondition for any cross-toolchain byte-diff and is the only byte-diff
leg that ships without external material. Its manifest
(`validation/scenarios/asmiigs_self_determinism.yaml`) has zero expected
divergences.

**Apple-reference legs — gated on local material (not distributed).**
CMake wires reference byte-diff scenarios (`byte_diff_atalk_port7`,
`byte_diff_serial`, `byte_diff_ad35driver`) behind `if(EXISTS ...)` guards
on locally-supplied reference binaries. On a public checkout those binaries
are absent, so the tests are not registered and are **not** part of the
201/201 gate. When a licensed reference is supplied, `check_byte_diff.cmake`
runs Rosetta's build against it and classifies every divergence per the D2
manifest; a slice-compare **ratchet** catches regressions while the diff is
driven toward zero.

**Modern closed-loop realization — the differential harness.**
`scripts/differential/` (registered as `differential_harness`, #23, and
`differential_harness_requires_proofs`, #24 — both in the gate) generalizes
D2 into a proof-level ladder. Skipped scenarios (missing fixtures, stub
emulators) never fail the suite; the `--require-proofs LEVEL=N` inventory
gate asserts a minimum count at a given rung:

```
 proof level        meaning                                   public status
 ─────────────────  ────────────────────────────────────────  ─────────────
 infrastructure     harness self-test / plumbing               harness_self_test (green)
 ratchet            within a shrinking tolerance budget        gated on local artifacts
 byte-diff          rebuilt bytes == shipped bytes (0 diff)    gated on local artifacts
 process-equiv      classified, evidence-backed divergence     gated on local artifacts
 behavioral         emulator-backed runtime proof              gated on emulator + image
```

Comparators available to a scenario: `binary_compare.py` (raw bytes +
region classification), `omf_compare.py` (OMF-semantic, via
`deasmiigs --compare`), and `disk_compare.py` (filesystem, via `diskiigs`).

Future work in this iteration:
- Supply reference material locally and drive the ratchet toward 0.
- Add the link-fidelity scenario (Iteration 6).
- Surface record-level (not just byte-level) OMF divergences via
  `omf_compare.py`.

### Iteration 6: link fidelity

**Focus**: byte-diff fidelity, link fidelity.

Extension of Iteration 5 through the link stage. Two modules with
cross-references. Compare linkiigs output to the reference linker's output
(locally-supplied).

Known subtleties: record ordering, ExpressLoad compression, relocation
encoding, segment coalescing. `linkiigs_determinism_minimal` (#10)
already proves link-stage self-determinism against the
`validation/references/linker_minimal/exec_linked.expected.omf` fixture.

### Iteration 7: emulator execution gate (Tier 1) — substantially complete

**Focus**: byte-diff fidelity, no-regression, annotations-as-validation.

D3 Tier 1 (direct execution) is built and running. The compile-through-execute
pipeline is proven end-to-end:

```
 .p / .c ──pciigs/cciigs──► .s ──asmiigs──► .omf ──linkiigs──► .omf
                                                                 │
                          lib65816_sim_load_omf (pack segments,  │
                          apply intra-seg relocs, resolve         ▼
                          intersegment + EXPR extern refs) ──► sim ──run──► assert
                                                                 │
                                    JSL $E10000 / $E100A8 trap ──┘ (toolbox / GS-OS)
```

Realized:

- `test_exec_harness` (#39): hand-assembled tests covering ALU, branches,
  JSL/RTL, frame prologue/epilogue with direct-page locals, stack-relative
  params, PEA-based multi-param calls, and large-frame self-pointer
  indirection.
- **Sim opcode coverage**: `libs/lib65816/src/sim.c` now decodes **209
  distinct `case 0x..` arms** — from an original ~15 up to the full
  compiled-code vocabulary (SEP/REP, all the transfers and push/pulls,
  JSL/JSR/RTL, JMP abs/long/indirect, DP / sr,S / abs-long / `(dp),Y` /
  `(dp)` addressing, ALU-immediate, memory INC/DEC, acc shifts, STZ, XCE,
  etc.).
- Default-case silent-NOP fallback replaced with a **loud stop** plus opcode
  diagnostic (`unknown_opcode`, `unknown_opcode_pc`), closing an
  Iteration-1-class silent-failure mode.
- **OMF bridge** (`test_exec_omf_bridge`, #13): `lib65816_sim_load_omf`
  loads a parsed multi-segment OMF, packs segments contiguously from the
  load address, applies intra-segment relocations, and resolves
  intersegment + EXPR-format extern refs by symbol name at sim-load time.
  The bridge's core proofs are `minimal` / `jsl_sub` / `pciigs_add` /
  `cciigs_add` / `linked_extern` / `crt0_pciigs`; it has since grown to
  ~100 sim-load-and-run subtests (2 unconditional asmiigs-only fixtures +
  ~98 `#ifdef OMF_FIXTURE_*`-gated compile-through-execute cases, each
  skipping cleanly when its fixture is absent).
- **First compile-through-execute proofs**:
  - `pciigs_add`: `r := 5 + 3` compiled via pciigs, assembled, loaded,
    run — global `r` reads `$0008` at the address asmiigs placed it.
  - `cciigs_add`: `r = 5 + 3;` compiled via cciigs, **linked via linkiigs**,
    run — deposits `$0008` in `r`.
  - `crt0_pciigs`: a crt0-linked variant exercising the production startup
    sequence (TextStartUp, SANEStartUp, SANEShutDown, QuitGS).
  - `hello_output` (`test_exec_omf_bridge::test_hello_output`): pciigs
    `writeln('hello')` compiled, linked, run, and its output **captured**
    through the bank-`$E1` toolbox trap.
- **Linker path**: the compiler back-end emits EXPORT directives for
  compiler-defined PROCs and globals (`libcg.cg_emit_proc_start` /
  `cg_emit_ds`) and IMPORT/EXTERN for referenced-but-undefined symbols on
  both front-ends (`libcg.cg_emit_import`); asmiigs assembles these into OMF
  and linkiigs resolves cross-module JSLs cleanly.

`WriteInt` and `WriteBool` output capture already landed
(`test_writeint_output` asserts `ans=42`; `test_bool_output` asserts the
`TRUE`/`FALSE` strings). **Remaining**: broader runtime exercises (file
I/O, wider library surface) and continued opcode expansion as new fixtures
uncover gaps (decimal mode, memory bit-shifts).

### Iteration 8: fuzz testing (each tool)

**Focus**: no-regression, community feedback.

AFL-fuzz (or libFuzzer) on each tool, extending the existing `fuzz_smoke`
(#11) and `lsp_fuzz` (#112) seeds. Per D4:

- Seed from validation corpus
- Every crash: minimize, diagnose, fix, fixture, log in CRASHES.md

Per-tool priorities:

- pciigs: expressions, variant records, WITH nesting
- cciigs: macro expansion, K&R function decls, typedefs
- reziigs: `#define` expansion, `type` declarations, nested `{...}`
- asmiigs: macros (AIF/AGO), expression functions, large files

### Iteration 9: annotation pipeline

**Focus**: annotation maturity, annotations-as-validation.

Stand up pass-2 annotation coverage for high-value modules. The pass-2
JSON schema is specified in
[`PASS2_ANNOTATION_SCHEMA.md`](PASS2_ANNOTATION_SCHEMA.md); no annotation
modules are populated in the public tree yet. Pipeline per module:

1. CIDAR pass-1 auto-annotate
2. Max-reasoning refinement (pass-2)
3. JSON schema validation
4. Cross-reference against the owned GS/OS reference (`docs/api/gsos`,
   `docs/api/toolbox`, `docs/rom`)
5. Commit each resulting `<module>.pass2.json`

Pick modules that are (a) small, (b) well-covered by the owned reference,
(c) exercise different subsystems.

### Iteration 10: refactor sweep

**Focus**: defensible modernization.

DRY pass. Concrete targets:

- Shared `find_include_file` helper in `platform/include/` (reziigs has
  case-insensitive fallback; cciigs and asmiigs don't)
- Shared `.sym` format library (if Iteration 2 stabilizes format)
- Shared deprecation-marker filter used by both `run_generic_corpus.cmake`
  and `asmiigs/tests/run_corpus.cmake`
- Consolidate `import_sym_file` × 2 copies in pciigs (parser.c + sema.c)

## Sequencing

```
Iteration 1 (silent-failure audit)      — foundational, enables all others
    │
    ├─→ 2 (sym pre-build + TYPE/REC)    — unlocks hidden pciigs bugs
    │     │
    │     └─→ 3 (large-frame codegen)   — LANDED (last pciigs codegen gap)
    │           │
    │           └─→ 4 (ABI check)       — prerequisite for byte-diff
    │                 │
    │                 └─→ 5 (byte-diff) — self-determinism green; refs local
    │                       │
    │                       └─→ 6 (link fidelity)
    │                             │
    │                             └─→ 7 (emulator execution, T1) — substantial
    │
    ├─→ 8 (fuzz testing)                — parallel, independent (seeds live)
    ├─→ 9 (annotation pipeline)         — parallel, ongoing (schema ready)
    └─→ 10 (refactor sweep)             — anytime, low priority
```

Critical path: ~15–20 sessions for full byte-identical →
executable-verified proof chain (Iterations 3 and 7 already substantially
retired parts of it).

Parallel tracks (8, 9, 10): no dependencies; can run alongside.

## Success criteria

Toolchain is "fully debugged" when:

1. ✅ 100% parse coverage on the validation corpus
2. ⏳ No allocator returns NULL unchecked anywhere (Iteration 1; hardening
   tests landed, full audit pending)
3. ✅ Large-frame codegen correct — no `warning:` for frames > 255 bytes
   (Iteration 3 landed); remaining corpus `uses` warnings tracked in
   Iterations 1–2
4. ⏳ Each tool has at least one byte-diff proof — asmiigs + linkiigs have
   the self-determinism proof (green); Apple-reference proofs await local
   material (Iterations 5–6)
5. ⏳ Compiled output runs correctly in emulator — **substantially proven**:
   compile-through-execute chain green, `writeln` output captured
   (Iteration 7); broader runtime exercises pending
6. ⏳ Each tool survives 1M+ random inputs crash-free (Iteration 8; smoke
   seeds live)
7. ⏳ High-value modules have pass-2 annotations (Iteration 9; schema ready,
   no annotation modules populated yet)
8. ⏳ No code duplicated across tools for the same operation (Iteration 10)

**Score**: **1/8 fully closed (#1)**, with #3 landed for the large-frame
class and #5 substantially demonstrated — the Tier 1 sim loads
asmiigs-produced OMF and runs it, and the full `.p → pciigs → asmiigs →
linkiigs → sim` chain executes through crt0 and the runtime library and
captures `writeln('hello')` output via the bank-`$E1` toolbox trap
(`test_exec_omf_bridge::hello_output`). Compiler-through-runtime output
capture is live; broader runtime exercises remain.

Iterations 1–10 push to **8/8**.

## Risks & open questions

- **Iteration 3** (landed): the subtle 65816 indirect-indexed addressing was
  de-risked by Iteration 7's emulator execution — the large-frame
  self-pointer path is now exercised in `test_exec_harness`.
- **Iteration 5**: the "need a known-good reference" chicken-and-egg is
  largely dissolved — self-determinism is the reference-free precondition,
  and the differential harness accepts locally-supplied references without
  shipping any. Driving the Apple-reference ratchet to 0 still requires
  licensed material the user supplies.
- **Iteration 7**: broader toolbox/GS-OS surface (T2) is the next
  complexity step; the trap-and-log model has held up so far.
- **Iteration 8**: AFL/libFuzzer on Windows/MSVC is limited; campaign-scale
  fuzzing may move to WSL or a Linux CI runner.

## Related design docs

- [`ARCHITECTURE.md`](ARCHITECTURE.md) — toolchain component layout and data flow
- [`ASMIIGS_BRANCH_RELAXATION.md`](ASMIIGS_BRANCH_RELAXATION.md) — the branch-relaxation passes referenced above
- [`PASS2_ANNOTATION_SCHEMA.md`](PASS2_ANNOTATION_SCHEMA.md) — Iteration 9 annotation schema
- [`../../ROADMAP.md`](../../ROADMAP.md) — strategic milestone sequence (M0 → M0.5 → M1)
</content>
</invoke>
