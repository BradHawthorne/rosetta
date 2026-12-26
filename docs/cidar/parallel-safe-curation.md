# Parallel-safe curation — distill-in-parallel → reconcile-serially

**Status**: engine architecture (Pre-flight Rail 4 of the Orchard distillation campaign).
**Date**: 2026-06-27 · **Branch**: `cidar-methodology`.
**Implements**: campaign charter Rail 4 (`design/orchard-distillation-campaign.md`) — *"distill-in-parallel
(read-only, emit candidates) → reconcile-serially (one curator folds candidates in, ordered: 5-way +
cross-subsystem merge + single INDEX update)."*
**Touches**: `.claude/workflows/cidar-enhance.js` (Phase 2D) + `.claude/commands/cidar.md` (Phase 4D) —
canonical and tracked in place as of v3; there are no `docs/cidar/` mirrors to keep in sync.
Golden-neutral (no `apps/*/src`, no `libs/`).

---

## 1. The problem: the shared library is single-writer state

The CIDAR DISTILL track curates recognized primitives into one **shared, self-organizing** library
(`stdlib/primitives/`). The Orchard campaign walks the GS/OS source **per subsystem** (the coverage-ledger
piece is the parallel unit — charter Rail 3), so at scale **many distillers run at once**.

But the library has state that **only one writer may touch at a time**:

| Shared resource | Why concurrent mutation corrupts it |
|---|---|
| `INDEX.md` (the catalog) | two jobs appending/moving rows clobber each other's edits; the taxonomy desyncs |
| `CURATION-LOG.md` (audit trail) | interleaved appends scramble the ordered reasoning trail |
| `primitives.macros.asm` (master include) | two jobs re-threading the include race; the assemble breaks |
| the **assemble gate** | a job asserting "green" while another is mid-edit gets a false verdict |
| **the 5-way `/decide` itself** | two jobs that BOTH recognize "block move" each conclude UNIQUE → a double-add / near-duplicate, defeating the no-near-duplicates invariant |

A naive "run N distillers in parallel" races every row. The campaign's coherency requirement
(self-organizing library under a parallel walk) makes this a **correctness** problem, not a perf one.

## 2. The architecture: two stages, one barrier

Split distillation so the **parallel** part touches no shared state and the **shared-state** part is
serial. A hard join barrier separates them.

```
                Enrich fan-out (per-batch annotation)  ─┐
                                                         ├─ parallel (read-only over the library)
   STAGE 1  distill-in-parallel ── one job per subsystem ┘
            • reads the library READ-ONLY (INDEX signatures, specs, stdlib) + the understanding
            • RETRIEVE + PROPOSE the 5-way + author owned-redrawn SPEC/impl text
            • EMITS candidates to its OWN staging file:  <libDir>/_staging/<run>/<subsystem>.candidates.json
            • writes NOTHING else under the library — no INDEX, no log, no include, no assemble
                                   │
                                   ▼   ── JOIN BARRIER (await all stage-1 + enrich) ──
   STAGE 2  reconcile-serially ── ONE curator, the SINGLE writer
            1. ORDER all candidates deterministically (subsystem order, then primitiveId)
            2. CROSS-SUBSYSTEM MERGE — two subsystems' same technique → ONE entry (both provenances)
            3. RE-RUN the 5-way /decide PER-FORM against the now-authoritative library
            4. ACT — fold the staged SPEC/impl text (owned-redrawn), spec-first
            5. HOUSEKEEP ONCE — one ordered INDEX.md + CURATION-LOG.md update; re-thread include once
            6. ASSEMBLE GATE once (asmiigs tests/test_primitives.s -I stdlib)
            7. RECORD one ordered CURATION-LOG row per candidate
            8. CLEAR the staging area
```

### Stage 1 — distill-in-parallel (read-only, candidate-staging)

One job **per subsystem** (`subsystems[]`, default `[runLabel]`). Each job:
- reads the shared library **read-only** — the `INDEX.md` Signature column (the recognition vocabulary),
  the existing specs/macros, the hand-authored `stdlib/`;
- RECOGNIZES candidate primitives from the free understanding; does the RETRIEVE + a **proposed** 5-way
  classification (UNIQUE/BETTER/MERGEABLE/IMPROVABLE/REDUNDANT) — a *proposal*, judged against a stale
  pre-fold view, deliberately re-judged in stage 2;
- authors the **owned-redrawn** LAYER-1 SPEC text + LAYER-2 impl body, so the serial step folds *text*,
  not re-derived understanding;
- **writes exactly one file**: `<libDir>/_staging/<run>/<subsystem>.candidates.json`. Nothing else.

Because every stage-1 job's only write target is its **own disjoint staging file**, and the library is
**read-only** to all of them, N jobs run concurrently with **zero shared-write contention**. There is no
INDEX/log/include/assemble mutation in stage 1 at all — those are stage 2's exclusive domain.

### Stage 2 — reconcile-serially (the single writer)

**Exactly one** curator runs, after the stage-1 join. It is the **only** agent that mutates the shared
library this run. It folds every staged candidate from every subsystem **in a deterministic order**
(by subsystem order, then `primitiveId`), which makes the result **reproducible** and gives every merge a
**full-candidate-set** view:
- **cross-subsystem merge is first-class** — if two subsystems independently recognized one technique
  (the `crossMergeHint` + signature match), they fold into ONE entry (spec unified, best impl kept, both
  provenances, summed occurrence). This is the same housekeeping as the cross-leg Mac-SPEC × GS/OS-IMPL
  merge, extended across the parallel fan-out;
- the 5-way `/decide` is **re-run per-form** against the library *as it grows* — a candidate proposed
  UNIQUE in stage 1 becomes MERGE/REDUNDANT once an earlier candidate in the order added the entry. That
  resolution is *exactly why the fold is serial*;
- HOUSEKEEP is **one ordered pass**: a single coherent `INDEX.md` update, the master include re-threaded
  **once**, the assemble gate run **once** at the end, the staging area cleared.

## 3. Why this is race-free (the invariant)

> **No two concurrent jobs mutate the shared library / INDEX.** Stage 1 is read-only over the library
> (writing only disjoint per-subsystem staging files); stage 2 is a single writer. The join barrier between
> them means a shared-library mutation never overlaps another.

Concretely:
- **No write–write race**: stage-1 jobs write disjoint files; stage 2 is alone. The only shared-library
  writer at any instant is the single stage-2 curator.
- **No read-stale-then-write race**: stage 1's classification is explicitly a *proposal*; stage 2 re-reads
  the authoritative library and re-judges, so a decision is never committed against a stale view.
- **No double-add**: the cross-subsystem merge in stage 2 sees ALL candidates before acting, so two
  subsystems' "block move" converge instead of double-adding.
- **One assemble verdict**: the gate runs once, after the whole fold — never against a half-applied edit.

## 4. Degenerate case + cost

A single-subsystem run (one binary, MODE B; or `subsystems=[runLabel]`) is just **N=1**: one stage-1
staging job, one stage-2 fold — identical behavior to the prior single-distiller design, now with the
candidate explicitly staged before the (single) fold. The split adds one staging file + one barrier; the
curation reasoning is unchanged. The win is purely that **N>1 is now safe** — the campaign can fan the walk
out per subsystem without racing the library.

## 5. Mapping to the engine

| Concept | `cidar-enhance.js` |
|---|---|
| subsystem fan-out units | `subsystems` arg (default `[runLabel]`) |
| staging root | `stageDir` arg (default `<libDir>/_staging/<runLabel>`) |
| stage 1 (parallel, read-only) | `distillStageJob(subsystem)` → `distillStageJobs`, run inside `parallel(enrichJobs.concat(distillStageJobs))` |
| join barrier | the `await parallel(...)` before `phase('Reconcile-Distill')` |
| stage 2 (serial single writer) | the `distill` agent (`label: 'distill:stage2:reconcile'`) |
| race-free claim surfaced | return `distillation.{subsystems, staged, crossSubsystemMerges, stagingCleared, libraryAssembles}` |

The MODE-S standing gate is unchanged: **the library re-assembles GREEN** — now asserted **once**, by the
single stage-2 writer, after the ordered fold.
