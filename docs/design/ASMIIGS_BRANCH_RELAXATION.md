# asmiigs Branch Relaxation — Design & Implementation

**Status:** SHIPPED and enabled by default. All three phases (BRA,
conditional branches, cascading fixed-point iteration) plus the
`EQU *` equate-shift follow-up landed 2026-04-23 and are part of the
current `asmiigs` code generator.

**Default:** ON. `--no-relax-branches` opts out (preserving the older
pessimized encoding for byte-for-byte backward compatibility).  The
`ASM_BRANCH_NARROW` environment override was removed by ledger ASM-184.

**Ticket:** ASM-FIX-001.

**Impact:** Forward-referenced short branches are no longer
pessimized — `asmiigs` now emits the same Merlin/ORCA/MPW short-form
encoding when the target is in range, closing a per-branch size gap
(1 byte per BRA, 3 bytes per conditional) that previously blocked
byte-identity with reference assemblers and could push
layout-sensitive sources past a `FillTo`/`CheckSize` boundary.

**Gate:** Covered by the project's `201/201` serial ctest suite,
including four relaxation-specific regression tests
(`asmiigs_relax_branches_*`). See
[Validation & regression tests](#validation--regression-tests).

---

## The problem

Before this change, `asmiigs` pessimized forward-referenced short
branches. On pass 1 the assembler sees `bra forward_label` but does
not yet know the target address (the label is defined later), so it
must reserve the worst-case size: 3 bytes (BRL form) for `bra`, or 5
bytes (an inverted-conditional + BRL trampoline) for `beq`/`bne`/….
On pass 2 the label IS known, but the two-pass structure had already
committed the site to the long form to preserve layout consistency
between passes — so it stayed long even when the short form fit.

The root is recorded in `codegen.c` as *Bug 311*: on pass 1 a
forward-referenced label has no address yet, so its unresolved symbol
resolves to value `0`. That makes a naive pass-1 "in-range" test
untrustworthy — with value `0` and a low site PC the computed offset
falsely appears in short-form range, yet the real target may be far
away once pass 2 resolves it. So rather than gate on the site PC,
`asmiigs` reserves the worst case for *every* unresolved forward
branch: the pass-1 paths at `codegen.c` ~1862 (conditional/`Jxx`) and
~2208 (`Bxx`) branch on `!expr_result.is_resolved`, not on the site
PC. Pass 2 then had to honor that reservation.

The bug had two cumulative effects:

1. **Bytes wasted** — 1 byte per forward BRA, 3 bytes per forward
   conditional trampoline.
2. **Byte-identity blocked** — `asmiigs` output differed from
   Merlin32 / ORCA / MPW output by the cumulative total, and on a
   layout-sensitive source (e.g. a ~77 KB driver whose source ends
   with `FillTo $1000`) the accumulated excess could overflow the
   fill target and fail the assembly outright.

The relevant sites live in `apps/asmiigs/src/codegen.c`:
- The pass-1 path reserves the long form and calls
  `record_expansion_site()` when the target symbol is unresolved.
- The pass-2 "forced expansion" path walks the recorded expansion
  sites and emits the long form.

---

## The fix: multi-pass relaxation

The two-pass structure (pass 1 = layout with worst-case sizes,
pass 2 = emission) is augmented with a **relaxation pass** that runs
after pass 1 has fully populated the symbol table and before pass 2
emits bytes:

```
                    apps/asmiigs/src/assembler.c
   ┌──────────┐     ┌──────────────────────────┐     ┌──────────┐
   │  PASS 1  │     │  cc65-style TRAMPOLINE    │     │  PASS 2  │
   │ layout,  │ ──▶ │  promotion (S-SCOPE)      │ ──▶ │ emission │
   │ worst-   │     └──────────────────────────┘     │ w/ final │
   │ case     │                  │                    │ (relaxed)│
   │ branch   │                  ▼                    │ sizes    │
   │ sizes;   │     ┌──────────────────────────┐     └──────────┘
   │ records  │     │ codegen_relax_branches_   │           ▲
   │ expansion│ ──▶ │ phase1()  (FIXED POINT)   │ ──────────┘
   │ sites    │     │  • re-resolve each site   │
   └──────────┘     │  • if short form fits,    │
                    │    tighten + shift symbols│
                    │  • repeat until 0 changes │
                    └──────────────────────────┘
```

The relaxation pass runs *after* the trampoline promotion so that the
scope state the relaxer resolves `@`-local targets against is the
same (post-promotion) state pass 2 will see — this ordering
(ASM-FIX-004) prevents the relaxer from committing a tighten against a
label pass 2 would resolve differently.

### Relaxation algorithm

`codegen_relax_branches_phase1()` (covers all three phases) iterates
every recorded expansion site to a fixed point:

```pseudocode
max_code_pc = max(site_pc over all sites) + 0x800   // equate heuristic bound

do {
    changed = false
    for each site in expanded_branch_list:
        if site.tight: continue
        target = resolve(site.target_name)          // now-populated symtab
        // offset the short form WOULD produce, accounting for this
        // site's own pass-1 over-reservation self-shift
        short_offset = target - (site.pc + short_size(site))
        if short_offset in [-128, 127]:
            delta = short_size(site) - long_size(site)   // negative
            // shift every position-dependent symbol in the same segment
            // whose value > site.pc by delta
            shift_symbols(segment=site.seg, threshold=site.pc, delta)
            // shift every later expansion-site PC in the same segment
            for each other site j in same seg with j.pc > site.pc:
                j.pc += delta
            site.tight = true
            changed = true
} while changed          // bounded by expanded_branch_count passes
```

Where:
- `short_size(site)` = 2 (BRA `rel8`, or `Bxx rel8` when it fits).
- `long_size(site)` = 3 (BRA → BRL `rel16`) or 5 (conditional →
  inverted-branch + BRL trampoline).

### Symbol shifting (`codegen_shift_symbol_cb`)

When a site tightens, every symbol positioned after it in the same
segment must move by the size delta. Shifting is gated by symbol
type and flags:

- **Shifted:** `SYM_LABEL`, `SYM_LOCAL`, `SYM_PRIVATE`, `SYM_PROC`,
  `SYM_ENTRY`, and relocatable `SYM_EQUATE` (the `LABEL EQU *`
  idiom — see below).
- **Never shifted:** symbols carrying `SYMF_IMPORTED`, `SYMF_FORWARD`,
  or `SYMF_ABSOLUTE` (externals, forward refs, hard numeric
  constants), and `SYMF_MULTIDEF` entries (a name defined in more
  than one segment collapses to a single symtab entry; moving it
  would corrupt the value other segments resolve by raw name, so
  both the shift callback and the tighten decision refuse to touch
  MULTIDEF names).

### Equate-shift fix (the `EQU *` edge case)

The initial implementation only shifted `SYM_LABEL`-family symbols.
`LABEL EQU *` creates a *relocatable* `SYM_EQUATE` tied to the
current PC (`expressions.c` propagates `is_relocatable` from a
leading `*` PC primary; before that fix the `*` primary was left
non-relocatable and the equate landed `SYMF_ABSOLUTE`). Because a
`SYM_EQUATE` is not in the `SYM_LABEL` family, the common MPW/ORCA-M
`PREAD2 EQU *` style of code labels stayed unshifted, so forward
branches targeting them appeared out-of-range once other sites
tightened — dropping the tighten rate sharply and emitting spurious
"BRA target out of range" warnings.

The fix includes `SYM_EQUATE` in the shift set, guarded by a
**code-PC-range heuristic**: an equate is treated as code-derived
(and shifted) only when its value falls within
`max(site_pc) + 0x800`. Hardware/ROM constant equates such as
`KBD EQU $C000` sit well outside that bound for any reasonable
segment and stay pinned. The equate shift itself is exercised by the
`asmiigs_relax_branches_equate_shift` regression test, while
`asmiigs_relax_branches_absolute_equate` pins the complementary guard
case — an absolute equate that must never move.

### Convergence

Relaxation terminates because each tightening only *decreases* total
size. Cascading tightenings occur (site A tightens → shifts labels →
site B now also fits short form) but are bounded by the number of
sites; the outer loop is capped at `expanded_branch_count + 1`
passes and exits early on the first zero-tighten pass.

### Edge cases

1. **Branch to external label** — never tightens; the target is
   linker-resolved and its distance is unknown at assemble time
   (`SYMF_IMPORTED` sites are excluded).
2. **Branch to a MULTIDEF / reused label** — refused, to keep the
   name→segment mapping 1:1 (see symbol shifting above).
3. **`@`-local targets** — scoped tightening always runs (it was behind
   `ASM_RELAX_LOCALS`, default ON, or the `ROSETTA_SCOPE2_TRAMPOLINE`
   gate; ledger ASM-184 removed the `ASM_RELAX_LOCALS` switch), and a
   settle re-resolution
   pass backs out any `@`-local tighten whose settled target no longer
   matches. This keeps the default (deterministic, golden-pinned) path
   stable.
4. **Segment boundaries** — a tighten in segment A only shifts
   symbols and sites in segment A; relaxation is effectively
   per-segment. Measuring is not: since ledger ASM-243 (2026-11-19)
   a target in another segment (PROC) of the same file is measured
   in flattened, packed-order PCs (`codegen_flattened_pc`), and each
   segment's previous length is kept in step when a branch tightens
   or backs out (`relax_note_seg_delta`). An in-range branch to an
   ENTRY/EXPORT label of a later PROC stays short, as ORCA/M and MPW
   AsmIIGS assemble it.

---

## Data structures

`codegen_t` tracks per-site metadata in parallel arrays, grown by
`record_expansion_site()`:

| Field | Meaning |
|-------|---------|
| `expanded_branch_pcs[]` | site PC (mutated as earlier sites tighten) |
| `expanded_branch_segs[]` | owning segment |
| `expanded_branch_is_bra[]` | 1 = BRA, 0 = conditional |
| `expanded_branch_target_names[]` | heap-owned copy of the target expression text (needed to re-resolve after pass 1) |
| `expanded_branch_tight[]` | post-relaxation flag; 1 ⇒ emit short form at pass 2 |
| `expanded_branch_outer_id[]` / `expanded_branch_proc_id[]` | scope keys for `@`-local / per-PROC resolution |
| `relax_branches` | master switch, set from `asm_options` |

---

## Pass-2 emission

The existing pass-2 forced-expansion block consults
`expanded_branch_tight[]` at the match point:

| Site | Tight? | Emitted form | Bytes | Opcode |
|------|--------|--------------|-------|--------|
| BRA | yes | `BRA rel8` | 2 | `$80` |
| BRA | no | `BRL rel16` | 3 | `$82` |
| Conditional | yes | `Bxx rel8` (native short form) | 2 | original mnemonic |
| Conditional | no | inverted `Bxx +3` then `BRL rel16` | 5 | inverted + `$82` |

The `asmiigs_relax_branches_absolute_equate` test pins the emitted
bytes exactly: a tightened forward BRA over a preserved absolute
equate assembles+links to `80 02 00 01 EA` (`BRA +2`, the guarded
constant, `NOP`).

---

## Plumbing

- `apps/asmiigs/src/assembler.c` — copies `options->relax_branches`
  into `codegen.relax_branches`, then calls
  `codegen_relax_branches_phase1()` after the trampoline pass and
  before pass 2. With `--verbose` it reports the tightened-site count
  and total site count.
- `apps/asmiigs/src/main.c` — parses `--relax-branches` (long-opt
  261, explicit ON) and `--no-relax-branches` (long-opt 262, opt
  out); the default is ON. (The `ASM_BRANCH_NARROW` env override was
  removed by ASM-184.) Both flags are documented under
  the `Optimization:` heading in `--help`.
- `CMakeLists.txt` (top level) — the optional M1a testrom
  differential scenario invokes `asmiigs --relax-branches` so it
  measures the relaxed output. It is guarded on the presence of
  `misc/gstestrom-main/` and skips cleanly when that third-party
  fixture is absent.

---

## Validation & regression tests

Four relaxation-specific tests ship in `apps/asmiigs/CMakeLists.txt`
and run as part of the `201/201` serial suite. Each drives the
`asmiigs` binary over a synthetic in-tree fixture and asserts an
exact size delta (or exact bytes), running the source both OFF and ON
so the delta is attributable solely to the flag:

| Test | Fixture | Assertion |
|------|---------|-----------|
| `asmiigs_relax_branches_bra_phase1` | `valid_65816_relax_branches.s` (3 forward BRAs) | shrinks by exactly 3 bytes (3 × 1) |
| `asmiigs_relax_branches_conditional_phase2` | `valid_65816_relax_conditionals.s` (2 BEQ + 1 BRA) | shrinks by exactly 7 bytes (2 × 3 + 1 × 1) |
| `asmiigs_relax_branches_equate_shift` | `valid_65816_relax_equates.s` (2 BRAs to `EQU *` labels) | shrinks by exactly 2 bytes (2 × 1) |
| `asmiigs_relax_branches_absolute_equate` | `valid_65816_relax_absolute_equate.s` | assembles + links to `80 02 00 01 EA` (absolute equate NOT shifted) |

All fixtures are owned, self-contained assembly sources; the tests
require no external corpus and always run on a clean public checkout.

### Optional corpus ratchets (skip gracefully)

Beyond the always-run unit tests, `apps/asmiigs/CMakeLists.txt`
registers **`if(EXISTS …)`-guarded** ratchets over a large private
firmware-source corpus (ORCA/M and MPW dialect) — a `FillTo`-overflow
budget check plus per-module clean-assembly gates (warning-count and
OMF-size ceilings). These exercise the relaxer at scale, but they do
**not** register on a public checkout that lacks the corpus, so they
never affect the public `201/201` count. The `FillTo` budget ratchet
tracks the residual overflow downward as further pessimization is
identified and closed (current budget: 380 bytes). Two additional
corpus gates track dialect breadth:
- `asmiigs_corpus_gsos_601` — assemble-rate floor `557/557` over the
  guarded firmware corpus (skips when absent).
- `asmiigs_corpus_gno` — soft ratchet, floor `70`, over an optional
  GNO (ORCA/M) source tree.

### testrom M1a differential scenario

The top-level build defines an optional **testrom** differential
*measurement* using Jawaid Bazyar's open `gstestrom` fixture
(`misc/gstestrom-main/`). It assembles `testrom.asm` with
`--relax-branches`, links to a flat binary, and compares against the
shipped 2 KB ROM region extracted from `fullrom2.bin`. This is a
diagnostic that quantifies relaxation's effect on the rebuild — it is
**not** a byte-equality gate, and the rebuild is **not** byte-identical
to the shipped image. Per the build record, enabling relaxation
tightens the three forward BRAs and drops the raw byte-mismatch against
the shipped region from **410 to 344 bytes**.

The remaining ~344-byte mismatch is understood to stem from a
source/binary divergence in the third-party fixture, **not** from a
Rosetta pessimization: the checked-in `testrom.asm` was revised after
the shipped binary was built (for example, hard-bank long-absolute I/O
accesses such as `lda $E0C010` — 4-byte `$AF`/`$8F` — where the older
shipped source used the 3-byte 16-bit-absolute forms `$AD`/`$8D`). A
small source-size change ripples through the flat-binary alignment, so
a raw byte-diff overstates the semantic delta. Closing it would require
editing the fixture source or rebuilding the shipped binary — neither
is a Rosetta concern. The scenario is guarded and skips cleanly when
`misc/gstestrom-main/` is absent.

### Regression risks the tests guard

1. Branches that legitimately need long form (> 127 bytes distance)
   must never be tightened — the fixed-point offset check is
   re-evaluated against settled symbol values.
2. The symbol-shift step must update every position-dependent
   reference to a shifted label; MULTIDEF and cross-segment names are
   deliberately excluded to keep the model sound.
3. Absolute / hardware-constant equates must never move — the
   `absolute_equate` test pins this.
4. The emitted OMF must reflect the tightened sizes, not the pass-1
   worst-case reservations — this is exactly what the size-delta tests
   assert by comparing the OFF vs ON output sizes.

---

## References

- `apps/asmiigs/src/codegen.c` — `record_expansion_site()`,
  `codegen_relax_branches_phase1()`, `codegen_shift_symbol_cb()`, and
  the pass-2 forced-expansion emitter (the "Bug 311" comments mark
  the underlying pass-1 unresolved-offset issue).
- `apps/asmiigs/src/assembler.c` — relaxation ordering relative to
  the S-SCOPE trampoline pass.
- `apps/asmiigs/src/main.c` — `--relax-branches` /
  `--no-relax-branches` flags.
- `apps/asmiigs/CMakeLists.txt` — the four relaxation regression
  tests and the guarded corpus ratchets.
- `apps/asmiigs/tests/integration/valid_65816_relax_*.s` — the owned
  fixtures.
- [`ARCHITECTURE.md`](ARCHITECTURE.md) — where `asmiigs` sits in the
  toolchain.
