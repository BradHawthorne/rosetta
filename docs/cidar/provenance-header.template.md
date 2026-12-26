# Per-file PROVENANCE HEADER template + the aggregate CREDITS ledger

**Status**: Pre-flight Rail 5 of the Orchard distillation campaign.
**Date**: 2026-06-27 · **Branch**: `cidar-methodology`.
**Implements**: charter Rail 5 (`design/orchard-distillation-campaign.md`) — *"per-file provenance
header + aggregate CREDITS ledger + the gate (folded into rail 2)."*
**Gated by**: `stdlib/primitives/tools/cidar_validate.ps1` (the `provenance-present` check + the
`owned-redrawn` 5-gram overlap heuristic) — the gate already exists; this doc supplies the *template*
the gate looks for and the *ledger* the credits aggregate into.
**Policy**: per [[provenance-attribution-policy]] + [[brad-classic-apple-ip-posture]]
(~40-yr-abandoned Apple media/code = fair game in our open hobby projects; credit the named authors)
+ [[fusion-fan-os-model]] (the OS is free/community-shared; the card is the product).

---

## 1. Why provenance is a rail, not a courtesy

Three jobs, all load-bearing:

1. **Ethics + lineage-auditability** — every distilled idiom traces to its named author + source
   module. The corpus is *owned-redrawn* (re-authored, never byte-copied), and the provenance line is
   the audit trail that lets anyone verify that claim against the cited source.
2. **M0 conformance** — the same provenance that names the source module is what an oracle harness
   cites when it proves the owned re-impl is contract-identical to that source's behavior.
3. **The owned-redrawn gate** — the validator's `owned-redrawn` 5-gram overlap check needs the
   provenance to *cite a concrete source file* so it can compare. A header that cites nothing can't be
   overlap-checked → provenance is what makes "owned-redrawn" enforceable, not just claimed.

---

## 2. The per-file PROVENANCE HEADER template

Every library file (`*.spec.md` SPEC, `*.macros.asm` impl) carries a PROVENANCE block. Two surface
forms — the gate (`cidar_validate.ps1`) accepts any of: `## PROVENANCE` (markdown), `**PROVENANCE**`
(bold inline), or `; PROVENANCE` (asm comment).

### 2a. For a `.spec.md` SPEC entry (markdown form)

```
## PROVENANCE

- **Source**: <corpus> <version> — `<relative/path/to/Module.aii>` (`<symbol>`/`<symbol>`/…)
- **Mode**: CIDAR <MODE-S source-input | MODE-B binary-recovery> — <round-trip gate state>
- **Authors** (from the source banners): <Name (INITIALS)> — <role>; <Name> — <role>; …
- **Leg / piece**: <leg> · `<piece-id from the coverage ledger>`
- **occ.**: <occurrence count> (frequency is signal — bumped on REDUNDANT)
- **Owned-redrawn**: re-authored in our spec/macro form; no <corpus> code copied.
```

### 2b. For a `.macros.asm` impl (asm-comment form, co-located with the spec block)

```
;==============================================================================
; PROVENANCE
;   Source : <corpus> <version> — <Module.aii> (<symbol>)
;   Mode   : CIDAR <MODE-S | MODE-B> — <gate state>
;   Authors: <Name (INITIALS)> — <role>; <Name> — <role>
;   Leg    : <leg> · <piece-id>     occ. <n>
;   Owned-redrawn: re-authored macro form; no <corpus> bytes copied.
;==============================================================================
```

### 2c. Field rules

- **Source** MUST cite a *concrete file* (the `owned-redrawn` overlap heuristic compares against it).
- **Authors** are lifted from the source's own banners/change-log (the pilot read them out of
  `Header.aii`). Use the initials the source uses (MSD, DAL, …) — they tie the dated change-log
  invariants to a person.
- **Mode** records whether a round-trip gate applies: MODE-S (source-input) has no binary round-trip;
  MODE-B (binary-recovery) asserts byte-identical re-assembly.
- **Leg / piece** ties the entry to its `orchard-coverage-ledger.md` piece-id (the resume/parallel
  unit) — so credits and coverage reconcile.

---

## 3. The aggregate CREDITS ledger

Seeded from the AppleShare-FST pilot. The reconcile step (Rail 4 stage 2) appends a row per newly
distilled piece — the named authors of every module the piece distilled, with their role. This is the
campaign-wide lineage record (the per-file headers are the leaves; this is the roll-up).

| Author (initials) | Role in the source | First credited in | Pieces |
|---|---|---|---|
| **Mark Day (MSD)** | AppleShare FST primary author (the FST internals, marshalling, name/path handling, metadata xlate) | `gsos.fst.appleshare` (pilot) | AppleShare FST |
| **Rob Turner** | GS/OS FST structure guidance + source examples (credited in `Header.aii`) | `gsos.fst.appleshare` (pilot) | AppleShare FST |
| **David A. Lyons (DAL)** | GS/OS 6.0.1 maintenance (the dated bug-fixes that reveal the load-bearing invariants) | `gsos.fst.appleshare` (pilot) | AppleShare FST |
| **(SS)** | final 6.0.1 version bump | `gsos.fst.appleshare` (pilot) | AppleShare FST |

> Corpus-level credit: **Apple Computer, Inc.** — original GS/OS 6.0.1 system source
> (~40-yr-abandoned classic-IP-fair-game; the OS distillation is owned-redrawn, no Apple code copied).
> Per [[fusion-fan-os-model]] the OS is free/community-shared; attribution is honored, not asserted as
> a license claim.

**Append discipline**: when a piece reaches `done` in the coverage ledger, the reconcile step adds
each named author of the modules it distilled here (new authors → new rows; already-credited authors
→ append the piece to their `Pieces` column + bump no count). The CREDITS ledger therefore grows
exactly with coverage — and a piece that names no author (a pure data dictionary) records the corpus
row only.

---

*Rail 5 satisfied: the per-file provenance header template exists in both surface forms the gate
accepts, the field rules make the owned-redrawn overlap check enforceable, and the aggregate CREDITS
ledger is seeded with the AppleShare-FST authors (Day / Turner / Lyons / SS) with an append discipline
that grows it with the coverage ledger.*
