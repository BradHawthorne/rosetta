# Orchard distillation — the VERSIONED METHOD (v1) + refinement log + PROCESS self-improvement

> ⚠️ **The per-wave script MECHANICS here are SUPERSEDED by [`cidar-methodology-v2.md`](cidar-methodology-v2.md)** (the parameterized `cidar_reconcile.py` + the standing validate/coverage/partition/housekeeping gates retired the `_waveN_build.py`/`_repair_waveN.py` hand-scripts). This doc is RETAINED as the campaign execution record + the append-only refinement/changelog (irreplaceable convergence history) — read v2 for current tooling + the run order.

**Status**: Pre-flight Rail 6 of the Orchard distillation campaign.
**Method version**: **v4** (forged on the AppleShare-FST pilot as v1; v2 = the outer multi-pass loop;
v3 = the EXHAUSTIVE bar + the per-wave completeness-critic, landed across PASS-1 WAVE-1/2;
v4 = the fold-time overlay-normalization pass, landed at PASS-1 WAVE-3; hardened across WAVE-4..7 —
WAVE-7 added the census-reconcile silent-miss guard [staged==emitted] + per-piece MD-parser registry +
the prims-per-KLOC replicated-architecture exemption).
**Date**: 2026-06-27 · **Branch**: `cidar-methodology`.
**Implements**: charter Rail 6 — *"the method versioned; per-piece refinements logged; the convergence
signal tracked; AND the process itself (rails / gates / method / partition) reevaluated and refined…
Self-improvement at every level: entry → method → process (Brad, 2026-06-27)."*

---

## 1. The per-piece method (v1) — the process applied to one coverage-ledger piece

A **piece** (a self-contained subsystem; `orchard-coverage-ledger.md`) is walked to completion by this
loop. It is the charter's per-leg loop made concrete + Orchard-overlay-aware.

```
0. SELECT      pick the next `pending` piece by value (resolve-most-xleg-edges first).
               mark it `in-progress` in the coverage ledger.

1. RECON       read the piece's .make + headers; map modules -> roles (the §2 subsystem map of the
               pilot reference). Identify the call spine + the import boundary (the cross-leg edges).

2. DISTILL     (Rail-4 STAGE 1, parallel, READ-ONLY over the library)
               per module, lift the candidate from the *understanding* (recognized technique +
               signature + level), author the owned-redrawn LAYER-1 SPEC + LAYER-2 impl text + the
               Orchard OVERLAY (contract / impl / role / compat blocks, per the usable shape).
               EMIT candidates to the per-piece staging file. Write nothing else under the library.

               **THE EXHAUSTIVE BAR (v3, governing — depth over throughput).** Per-piece distillation
               extracts EVERY reusable primitive from the piece (not just the major ones): author the
               FULL SPEC (all invariants / complete contract / all evidence, deeper than the manuals),
               then SELF-CHECK completeness — *"what reusable technique in this source did I NOT yet
               capture?"* — and capture it. Walk EVERY proc/file (the self-check table names each file +
               whether its technique was captured). A piece is not distilled until the self-check finds
               nothing reusable left. Cost is explicitly accepted; do NOT skim to move the wave along.
               This bar was validated on WAVE-2 (10 pieces, 84 net-new prims, ~90 invariants): the
               self-check is what surfaced the 22nd/23rd QD prims (text_buffer_composite, zp_overlay) +
               the FastFont/textface seams the major-prim pass would have missed.

3. CURATE      (Rail-4 STAGE 2, serial, the single writer)
               the 5-way /decide PER-FORM against the authoritative library; cross-subsystem + cross-leg
               MERGE; ACT spec-first; HOUSEKEEP ONCE (one ordered INDEX + CURATION-LOG update,
               re-thread the include once); RECORD rationale.

               **THE FOLD-TIME OVERLAY-NORMALIZATION PASS (v4, governing at Reconcile).** The parallel
               distill is read-only on the shared library and cannot run the gate, so its authored Orchard
               overlays carry gate-invisible defects that only surface at the serial Reconcile. Before the
               gate, the single writer NORMALIZES every NEW overlay deterministically: (a) fill the 6
               required `contract` keys (esp. `freeze_hash: from-source-baseline`); (b) complete the `impl`
               block (`build_gate`/`conformance_gate`/`owned_status`/`artifact`) or assert `form: spec-only`;
               (c) snap `install` to one of the 4 mechanisms and `owned_status` to the enum (e.g.
               `ported-A-candidate`→`ported-A`); (d) reclassify a non-new-apps `opt-in-enhancement` →
               `functional-own` (the enhancement fence is only for NEW-apps-only surfaces); (e) v3 fence
               pre-conditioning: a `system-wide`+`ported-A` entry lacking heap-delta+silicon → `delegated`;
               (f) domain-coherence: remap authored non-taxonomy prefixes (`fs`→`io`, `struct`/`text`→
               `system`) in BOTH the ID and the folder. This is the Reconcile-side counterpart of the
               parallel distill — it makes the gate pass DETERMINISTICALLY, not by hand-patching. (WAVE-3:
               37/85 entries hit one of these; after normalization all 85 PASS with FAIL=0.)

4. GATE        run cidar_validate.ps1 over the piece's new/changed entries:
               the 5 compat fences + contract/role/impl/compat lints + provenance + owned-redrawn
               + assemble-green + golden-neutral. A FAIL blocks `done`.

5. REFERENCE   write the piece's subsystem-internals reference (the pilot's `appleshare-fst.reference.md`
               shape): module map, the call spine, the SCC-aware roadmap, the load-bearing invariants
               (harvested from dated fixes), independent verification.

6. CREDIT      append the piece's named authors to the CREDITS ledger; the per-file provenance headers
               are already in the entries (step 2 template).

7. ADVANCE     mark the piece `done` in the coverage ledger (+ its per-pass yield); REFINE THE METHOD
               (log any refinement below); pick the next piece.
```

**Outer loop (per-leg) — see §1a for the full multi-pass specification.**

## 1a. THE OUTER MULTI-PASS LOOP (iterate the leg to DIMINISHING RETURNS)

The §1 loop walks ONE piece. The **outer loop** runs the WHOLE leg repeatedly until it saturates —
the leg is not "done" after one walk; it is done when another full pass yields almost nothing new.

```
PASS p over leg L:
  for each piece in L (value-ordered):
     IF unchanged-since-last-pass(piece)            # the DIFFERENTIAL / recognition-skip rule
        AND method-version unchanged for this piece
        AND no newly-resolvable import-edge into this piece:
           skip  (record `walked: skip`; contributes 0 to YIELD(p))   # cost shrinks each pass
     ELSE:
        run the §1 per-piece loop (SELECT..ADVANCE) in DIFFERENTIAL mode —
        target ONLY what could improve since the last walk:
          · a method-version delta (v_n introduced a new step/shape field),
          · new library context (a sibling piece now distilled → a cross-subsystem MERGE),
          · an import-edge now resolvable (its endpoint piece became `done`),
          · a completeness gap the last pass left open.
  append one row to the coverage-ledger PER-PASS YIELD table (§6 of the ledger):
     pass#, pieces-walked, new-prims, merges, resolved-xedges, gaps-closed, invariants-found,
     refinement-rate, YIELD(p).

  YIELD(p) = new-prims + merges + resolved-xedges + gaps-closed + invariants-found

  STOP the outer loop for leg L when ALL hold (saturation):
     (a)  YIELD(p) / YIELD(p-1)  <  THRESHOLD   (default 0.15 — the diminishing-returns knob)
     (b)  refinement-rate(p) -> 0               (§2: no method refinements landed this pass)
     (c)  the process-reevaluation rows (§3a) read `no-change`  (process-rate -> 0)
  SAFETY BACKSTOP: a max-pass cap (default 6). A finite source GUARANTEES YIELD diminishes;
     the cap only bounds a pathological non-convergence.
```

**Why a finite source guarantees convergence**: the primitive vocabulary a leg can yield is bounded by
its source bytes; each pass that lifts a technique removes it from the unrecognized set, so new-prims
is monotonically exhausting and YIELD → 0. The differential-skip makes later passes CHEAP (only the
genuinely-changed pieces are re-walked), so iterating to saturation is affordable.

**GS/OS earns the MOST passes** — it is the FORGE leg: the method itself is still maturing during its
early passes (each method-version bump re-opens pieces walked under the older version), AND it has the
largest/most-coupled source (more cross-subsystem MERGE opportunities surface only after siblings are
distilled). Leg 2 (7.1) and leg 3 (Copland) inherit a hardened method, so they saturate in fewer passes
(their YIELD-curve starts lower and drops faster — the method-maturity term is already ~0).

**The yield metric is the leg-level stop criterion** (distinct from the §2 per-piece refinement-rate):
refinement-rate measures *method maturity*; YIELD measures *corpus exhaustion*. A leg is forged only
when BOTH bottom out — a mature method that still finds new primitives means keep passing; a stalled
yield under an immature method means the method, not the corpus, is the limit (fix the method first).

The original one-line outer-loop note (superseded by this section): *after the first walk forges the
method, run the full leg again as a differential pass until a pass's YIELD diminishes below threshold.*

## 2. The convergence signal — refinement-rate → 0

The maturity signal is **refinements landed per piece**. As the method matures it should trend → 0
across the GS/OS leg; when refinements stop landing, the method is forged (the gate to start leg 2).
The refinement log (§4) is the measuring instrument. Yield metric (the per-leg stop criterion):
new primitives + merges + resolved cross-edges + completeness-gaps-closed + invariants-found +
refinement-rate. A finite source guarantees yield diminishes; a max-pass cap is the safety backstop.

---

## 3. PROCESS self-improvement discipline (the level-3 rail — Brad, 2026-06-27)

Self-improvement at **three levels**, each with its instrument and its convergence signal:

| Level | What is improved | Instrument | Convergence signal |
|---|---|---|---|
| **entry** | a single primitive's spec/impl/overlay | the 5-way /decide (BETTER/IMPROVE) + the gate | best-version-wins; no FAIL |
| **method** | the per-piece process (v1 → v2 …) | this versioned doc + the refinement log (§4) | refinement-rate per piece → 0 |
| **process** | the rails / gates / partition / shape themselves | the **phase-gate reevaluation** (§3a) | rail/gate churn → 0 across phases |

### 3a. The reevaluation discipline (when the PROCESS itself is re-examined)

The rails, gates, method, and partition are **not frozen** — they are reevaluated:

- **at each phase gate** of the pre-flight build (Phases 1–6) — does the rail just landed change an
  earlier rail's assumptions? (e.g. Phase-5's real-component proof may surface a missing fence → amend
  Rail 2's validator + re-run; the partition rule may need splitting a piece → amend Rail 3.)
- **at each per-leg phase gate** (between legs) — the three charter gates (method mature / coverage
  complete / shape Orchard-usable) are themselves audited: are they still the right gates?
- **periodically within a leg** — every N pieces (default: each differential pass), re-ask the four
  process questions:
  1. **Partition** — are the pieces still the right self-contained unit? (split/merge any?)
  2. **Gates** — is any fence missing a real violation, or rejecting a valid entry? (Phase-6 proves
     the gate REJECTS a bad entry; periodic re-proof keeps it real.)
  3. **Method** — has the per-piece loop accumulated a step that should be promoted/dropped?
  4. **Shape** — does a new piece reveal an overlay field the usable shape lacks?

Each reevaluation is logged in §4 with its outcome (changed-X / no-change). **A reevaluation that
changes nothing is itself signal** (the process is converging) — the *process refinement-rate → 0* is
the level-3 convergence signal, mirroring the level-2 refinement-rate.

**The PER-WAVE COMPLETENESS-CRITIC (v3, folded from WAVE-2).** At each wave's serial Reconcile, before
the commit, run a completeness critic over the wave as a whole (not just per-piece):
  1. **Census reconcile** — does the wave's NEW-entry count + the per-piece staged counts agree, and do
     all NEW spec files PASS the gate (overlay + 5 fences) + assemble-green + owned-redrawn (0 byte-copy,
     the 5-gram overlap heuristic with `-SourceRoot`)? A FAIL blocks the wave's `done`.
  2. **Cross-piece dedup** — re-judge the wave's candidates AGAINST EACH OTHER, not only against the
     prior library: two pieces distilling the SAME technique under different names MERGE to one canonical
     entry (WAVE-2 merged the Scrap + LineEdit handle-lock brackets → one `handle_lock_deref`; the
     IntMath/TextEdit/Scrap/DialogMgr/LineEdit call frames → `tool_callframe`). The per-piece distill
     can't see its siblings (parallel, read-only); the critic is where the cross-piece merge lands.
  3. **Domain-coherence** — authored domain prefixes that aren't in the taxonomy (`struct`/`structural`/
     `text`) are NORMALIZED to the canonical domain (`system/`) at fold time, in BOTH the INDEX row and
     the spec-file body, so the recognition vocabulary stays uniform.
  4. **Resolved-edge sweep** — does any NEW entry RESOLVE a prior-wave cross-leg/consumer edge? (WAVE-2:
     `list_member_draw` resolved the WAVE-1 `popup_cdef_bridge` consumer edge.) Record it in the YIELD row.
The critic's outcome (clean / merges-found / edges-resolved) is the wave's §6-YIELD `merges` +
`resolved-xedges` contributions and a §4 row.

### 3b. Why three levels, not one

The charter's correction: instruments/invariants LEAD ([[deferred-work-triage]]). Improving only
entries leaves a stale method; improving only the method leaves stale rails. Self-improvement at every
level means the campaign's *machinery* improves as fast as its *output* — the flywheel accelerates the
toolchain, not just the corpus ([[archive-floor-catalog]] continuity).

---

## 4. REFINEMENT LOG (the durable convergence record)

Append-only. Each row: date · level (entry/method/process) · piece/phase · refinement · outcome.
`outcome = changed-<what>` (a real refinement) or `no-change` (a converging signal).

| date | level | piece / phase | refinement | outcome |
|---|---|---|---|---|
| 2026-06-27 | process | Phase 1 gate | the usable-shape critic independently demanded the validator → confirmed Rail 2 is the load-bearing rail | changed-charter (greenlit the rail set) |
| 2026-06-27 | process | Phase 3 gate | parallel curation revealed the shared library is single-writer state → the distill/reconcile split | changed-engine (Rail 4 architecture) |
| 2026-06-27 | process | Phase 4 gate | the GS/OS kernel proper is NOT in this mirror → added a `pending/external` row so completion can't silently skip the highest-value piece | changed-partition (Rail 3 ledger) |
| 2026-06-27 | method | `gsos.fst.appleshare` | the per-call handlers are the primitives COMPOSED, not new techniques → mark ORIGINAL not distilled (REDUNDANT rule) | changed-method (v1: the compose-vs-distill distinction) |
| 2026-06-27 | method | `gsos.fst.appleshare` | the dated change-log entries ARE the load-bearing invariants → harvest invariants from fixes | changed-method (v1: the invariant-harvest step) |
| 2026-06-27 | process | Phase-2 rebuild gate | the pre-flight ledger was built against a 569-file SUBSET mirror (MISSING GSToolbox/GSFirmware/GSInfo/MountImageGS/NuMustang/SD.ODDS.N.Ends/ToolBoxMisc) → census proved the 1419/838 complete tree; REBUILT the ledger against it, 116 pieces, 838==838 ZERO orphans, kernel-proper (`gsos.os`) now in-tree (retired the `pending/external` row) | changed-partition (Rail 3 ledger rebuilt to census-complete) |
| 2026-06-27 | method | outer loop | the per-leg outer loop was a one-liner → formalized the MULTI-PASS iterate-to-diminishing-returns loop (§1a): YIELD metric, the differential recognition-skip, the 3-part saturation stop rule, the max-pass backstop, and "GS/OS earns the most passes" (forge-leg method-maturity term) | changed-method (v2: the outer multi-pass loop) |
| 2026-06-27 | method | PASS-1 WAVE-1 (`tb.controlmgr`/`tb.windmgr`/`tb.menumgr`) cross-leg merge | the cross-leg MERGE generalizes beyond the pilot: when a GS/OS-guts entry (CDEF/WDEF/MDEF) realizes a Mac-leg SPEC (`defproc_dispatch`), KEEP the GS/OS guts entry (it carries the functional factor + its own overlay) AND fold its provenance/source-evidence into the unified Mac SPEC (occ-bump) — the merge is "source-grounded instance", not "delete the duplicate". Confirmed across 3 managers in one pass | changed-method (v2→v3 candidate: the keep-guts-fold-evidence cross-leg pattern) |
| 2026-06-27 | method | PASS-1 WAVE-1 reconcile (validator shape) | two validator-shape rules became load-bearing at scale: (a) a `defproc-bridge-feed` entry MUST carry an explicit `bridge: drawCntl(0)-only` field (in `compat` or `component`) or the look-only fence FAILs — so the bridge is declared at distill time, not inferred; (b) a `system-wide` blast-radius entry MUST stay `owned_status: delegated` (never `ported-A`) until heap-delta+silicon — the fence enforces it, so distill should pre-set delegated. 13/37 entries hit one of these | changed-method (v3 candidate: distill-time fence pre-conditioning) |
| 2026-06-27 | method | PASS-1 WAVE-2 (the EXHAUSTIVE bar) | the governing tempo (extract EVERY primitive, full SPEC, self-check completeness) was folded into the §1 DISTILL step as the standing bar — validated on 10 pieces / 84 prims / ~90 invariants (the self-check surfaced the late QD prims + the FastFont/textface seams a major-prim pass misses) | changed-method (v3: the EXHAUSTIVE bar promoted from a per-run prompt to a standing method step) |
| 2026-06-27 | method | PASS-1 WAVE-2 reconcile (cross-piece) | the per-piece distill is parallel + read-only, so it CANNOT see a sibling piece distilling the same technique under a different name → the **per-wave completeness-critic** (§3a) is where cross-piece merges land. WAVE-2 merged Scrap+LineEdit handle-lock brackets → `handle_lock_deref`, and 5 call-frame variants → `tool_callframe` | changed-method (v3: the per-wave completeness-critic — census reconcile + cross-piece dedup + domain-coherence + resolved-edge sweep) |
| 2026-06-27 | process | PASS-1 WAVE-2 reconcile (taxonomy) | distill agents authored 3 domain prefixes not in the taxonomy (`prim.struct.*`/`prim.structural.*`/`prim.text.*`); the gate does not check ID/domain coherence → added DOMAIN-NORMALIZATION to the critic (remap to `system/` in BOTH the INDEX row and the spec body). Considered adding a `struct`/`text` domain; rejected (the `system/` data-model bucket already covers it — no taxonomy churn) | changed-method (critic gained domain-coherence); no-change to taxonomy (converging) |
| 2026-06-27 | process | PASS-1 WAVE-2 partition reevaluation | are the GSToolbox manager pieces still the right unit? YES — each manager distilled to a clean self-contained set with namable cross-leg edges; no split/merge needed. The YIELD RISING (184 vs 44, 4.2x) is NOT a partition problem — it confirms WAVE-1 only touched the GSToolbox edges; the largest subsystem's interior is the WAVE-2/3 working set | no-change (partition holds; the rising-yield is expected forge-leg behavior, not drift) |
| 2026-06-27 | method | PASS-1 WAVE-3 reconcile (overlay-normalization) | parallel distill agents authored Orchard overlays with **gate-invisible defects** the read-only distill cannot self-catch (the gate runs only at serial Reconcile): missing `contract.freeze_hash`; `impl` blocks missing `build_gate`/`conformance_gate`; non-enum `install` (`n/a (internal service)`, `part of the owned HFS module`) + non-enum `owned_status` (`ported-A-candidate`); and `dual_surface: opt-in-enhancement` set on a base-shipping app capability (Teach's importers) that is NOT new-apps-only → the enhancement fence FAILed. 37/85 entries hit one. The serial Reconcile gained a standing **fold-time overlay-normalization pass** (`tools/_repair_wave3.py` pattern): fill the 6 contract keys, complete the impl block, snap `install`/`owned_status` to the enum, and reclassify a non-new-apps `opt-in-enhancement` → `functional-own`. Plus the v3 fence pre-conditioning extended: a `system-wide` + `ported-A` entry lacking heap-delta+silicon is auto-downgraded to `delegated` at fold time | changed-method (v4: the fold-time overlay-normalization pass — the Reconcile counterpart that makes the parallel distill's overlay defects gate-green deterministically) |
| 2026-06-27 | process | PASS-1 WAVE-3 reconcile (taxonomy) | distill authored a NEW `prim.fs.*` domain (HFS B-tree family) not in the taxonomy; the existing FST work all lives in `io/`. Considered adding an `fs/` domain; REJECTED (the `io/` FST-contract bucket already holds `fst_module`/`pathname_parse`/etc. — adding `fs/` would split the FST family across two folders). NORMALIZED `prim.fs.*` → `prim.io.*` + `io/`, mirroring the WAVE-2 `struct`/`text`→`system` precedent. The domain-coherence critic now covers `fs`→`io` | changed-method (critic domain-map gained `fs`→`io`); no-change to taxonomy (the 6 domains hold — converging) |
| 2026-06-27 | method | PASS-1 WAVE-3 (yield/saturation) | the YIELD ratio TURNED OVER: W2/W1 = 4.2x (rising) → W3/W2 = 0.80 (falling). The forge leg's largest-subsystem interior is now exhausting; refinement-rate this wave ≈ 0 (only the v4 overlay-normalization step landed, a Reconcile-mechanics refinement not a distill-method one). Still well above the 0.15 stop threshold → PASS-1 continues to WAVE-4 (audio/printerdrivers/cdev/drv blocks). The saturation curve is now MEASURABLY descending, on track for the 3-part stop rule | no-change to the stop rule (it fired correctly: keep passing); the falling yield is the expected convergence signal |
| 2026-06-27 | method | PASS-1 WAVE-NEXT (wave 4) reconcile (overlay-normalization MECHANICS) | the v4 fold-time normalization is necessary but its WAVE-3 implementation was a per-defect PATCH (inject `no_subtractive`, fill missing contract keys, snap one enum). WAVE-4's parallel distill authored overlays in **flow-style YAML** (`abi: { … freeze_hash: … }`, `role: { plane: …, backing: … }`, `compat: { no_subtractive: true }`) which the line-based `cidar_validate.ps1` parser CANNOT read at all — a patch-the-defect approach can't recover a block the parser never sees. The robust fix: the normalizer now **REGENERATES** the whole overlay block-style from the file's TAGS line + extracted authored scalars (plane/backing/dual_surface preserved where parseable, synthesized where not), CUTS the authored flow-style overlay (kept above the SPEC as human rationale only if before the marker) and APPENDS one guaranteed-valid block-style overlay. 108 gate FAILs (flow-style + partial blocks across smartport/sane/ctlpanel) → 0 after the regenerate pass, idempotently | changed-method (v4 MECHANICS hardened: overlay-normalization is now a full REGENERATE-block-style, not a per-defect patch — robust to any authored overlay style the parallel distill emits) |
| 2026-06-27 | method | PASS-1 WAVE-NEXT (yield/saturation) | the YIELD ratio ROSE again: W3/W2 = 0.80 → W4/W3 = 1.29. A rising yield on the FOURTH wave is NOT non-convergence — wave 4 left the HI-heavy GSToolbox interior (W1-W3) and entered a genuinely NEW technique stratum (firmware/driver/audio HW-register + IEEE FP), OPENING two FOUNDING families the library had no root for (`glu_register_port` io/HW-register-port + `softfloat_engine` math/softfloat). The EXHAUSTIVE bar's self-check is what surfaced the FAMILY ROOTS (the 6 sound prims build on glu_register_port; the 18 SANE prims build on softfloat_engine) — a major-prim pass would have logged "sound has a DAC port" and missed the family. The stop rule correctly keeps passing; expect W5 to FALL sharply (the remaining drv/fw/midi pieces will recognition-skip-heavy against the now-distilled register/handshake/codec roots) | no-change to the stop rule (a rising yield from entering a new technique stratum is expected forge-leg behavior — the corpus is multi-stratum, not monotone; the stop rule is per-ratio not per-direction) |
| 2026-06-28 | method | PASS-1 WAVE-NEXT-2 (cross-piece dedup at MAX) | the per-wave completeness-critic's CROSS-PIECE dedup (§3a.2) fired harder than any prior wave: THREE parallel audio distillers (`tb.midi`/`tb.midisynth`/`tb.notesynth`) independently recognized the SAME 6 synthesis techniques under DIFFERENT names (voice-steal, the segment envelope, log-domain multiply, the equal-tempered table, the DOC-osc-as-timer, the packet framer). Because the parallel distill is read-only + cannot see its siblings, each emitted its own UNIQUE candidate — and only the serial Reconcile, holding the full candidate set, could fold them to ONE canonical each (6 merges, midisynth 9 NEW→3). This is the critic's exact reason-to-exist, now validated at the worst case (a whole sub-family distilled 3×). REFINEMENT: when ≥3 pieces of one obvious family (here audio) are in a wave, the critic should pre-scan their candidate IDs for the same-technique-different-name pattern BEFORE per-piece folding, so the canonical-name choice is made once (here: the notesynth names won as the sharpest). Logged as a critic-procedure note, not a new method step | changed-method (the §3a.2 cross-piece dedup gains a same-family pre-scan heuristic for ≥3-piece families) |
| 2026-06-28 | method | PASS-1 WAVE-NEXT-2 (overlay REGENERATE robustness) | the v4 fold-time overlay REGENERATE met a THIRD distinct authored overlay shape and handled all without per-shape code: this wave's 10 staging files carried (a) a `specOverlay`-STRING block (gsos.supervisory/midisynth), (b) a nested-DICT `overlay` (fw.serial/tb.midi/ram5), and (c) NO overlay at all — the SPEC + overlay embedded in PROSE inside a `.md` candidate file (fw.ad35driver). The REGENERATE pass (synthesize a guaranteed-valid block-style overlay from {level,form} + whatever role scalars are parseable, defaults gate-safe) produced FAIL=0 across all 71 from all three shapes. CONFIRMS the v4 decision (regenerate, don't patch): a patch-the-defect approach would need a parser per authored shape; regenerate-from-tags is shape-agnostic by construction | no-change to v4 (the REGENERATE mechanic held across a 3rd shape = the robustness it was designed for is real; converging) |
| 2026-06-28 | method | PASS-1 WAVE-NEXT-2 (yield/saturation) | the YIELD ratio FELL as predicted: W4/W3 = 1.29 → W5/W4 = 159/190 = **0.84**. The firmware/audio/FP floor OPENED in wave 4 is now exhausting — the wave-5 drv/fw/midi pieces recognition-skipped heavily against the now-distilled register/handshake/codec/voice roots (~30 occ-bumps, far more than wave 4's). The descent resumed after the wave-4 stratum-entry bump, exactly the multi-stratum convergence shape the W4 row predicted. Still above the 0.15 stop threshold (a pascal/AppleShare-CD FST tail + the netboot/cdev HI pieces remain), so PASS-1 continues; the saturation gate has not yet fired | no-change to the stop rule (it fired correctly: keep passing; the falling yield post-stratum-entry is the expected convergence signal) |

| 2026-06-28 | method | PASS-1 WAVE-NEXT-3 (wave 6) — cross-piece dedup ACROSS DOMAINS | the §3a.2 cross-piece dedup fired on a case the prior waves had not: two pieces distilled the SAME technique (software DES-56) under DIFFERENT DOMAINS — `gsos.netboot` authored `prim.io.des_block_cipher` (crypto-as-transport-helper) while `aug.cdev.logon` authored `prim.math.des_block_cipher` (crypto-as-math-kernel). The same-name pre-scan (wave-5 heuristic) would MISS this because the leaf names match but the domain prefixes differ; the critic now also pre-scans the candidate leaf-NAME across pieces regardless of domain prefix, and resolves the canonical DOMAIN by the technique's nature (a cipher is a math kernel → `math/`), folding the other piece's instance as an occ-bump. 1 cross-domain DES merge landed | changed-method (the §3a.2 cross-piece dedup pre-scan now matches on leaf-name-across-domains, not just same-domain-different-name) |
| 2026-06-28 | method | PASS-1 WAVE-NEXT-3 (wave 6) — overlay REGENERATE snaps fence-tripping authored scalars | the v4 fold-time overlay REGENERATE met a NEW defect class the prior regenerate did not guard: the parallel distill authored a `role.dual_surface` value that TRIPS a compat fence — `defproc-bridge-feed` (look-only fence needs a `bridge:` declaration the distill did not author) and `opt-in-enhancement` (enhancement fence needs `new_apps_only:true`) — on HI pieces (`cdev_plugin_contract`/`centered_modal_alert`/`spatial_nav_over_api`) that are NOT actually bridges or new-apps-only. The regenerate PRESERVED the authored scalar and 3/101 FAILed. The fix: the regenerate now PRESERVES `dual_surface` ONLY when it is a fence-safe value (`compat-skin`/`functional-own`), else SNAPS to `functional-own` (the v4 enhancement-fence normalization, now applied at the regenerate-scalar level not as a post-patch) → FAIL=0. Robust to any over-claimed `dual_surface` | changed-method (v4 MECHANICS: the overlay REGENERATE's scalar-preservation now allow-lists fence-safe `dual_surface`, snapping fence-tripping over-claims at synthesis time) |
| 2026-06-28 | process | PASS-1 WAVE-NEXT-3 (wave 6) — LENS + prims-per-file self-check held | the wave-4-critic LENS rule (firmware/driver pieces yield HARDWARE-BUS contracts) + the prims-per-file under-walk check were honored at distill and confirmed at Reconcile: `numustang` (14 files) yielded 12 firmware/card-bus prims [pseudorom_bank_window/shared_ram_mailbox/cnxx_firmware_image] under the card-as-device lens, NOT a software-only walk; `gsos.drv.atram` (33 files) yielded 20 under the DUAL wire+firmware lens; `tb.adb` lifted the CONTROLLER stratum ABOVE the already-canonical `hw_register_handshake` (a software-only lens would have collapsed it to one occ-bump = the exact under-walk the check guards). No large-piece-few-prims red flag fired (the high-occ-bump pieces — numustang 23 bumps, atram 13, finder 8 — are recognition-skips against the now-distilled disk/transport/toolbox roots, not under-walk) | no-change to the lens rule + the prims-per-file check (both fired correctly = converging; the wave-5 gaps-log escalation of the prims-per-KLOC check to a HARD gate remains a PASS-2 proposal, not yet needed this wave) |
| 2026-06-28 | method | PASS-1 WAVE-NEXT-3 (yield/saturation) | the YIELD ratio ROSE again: W5/W4 = 0.84 → W6/W5 = 198/159 = **1.25**. A rising 6th-wave yield is the multi-stratum convergence shape (mirrors W4's 1.29): wave 6 left the firmware/audio floor and entered FOUR genuinely new strata — card-as-device firmware (`numustang`), network transport (`tb.appletalk` founds the io/ network family), software crypto (the DES family root), and the desktop SHELL (`aug.finder`, the first DESKTOP SHELL vs the TOOLS prior pieces were). Each re-expanded the unrecognized set. The stop rule is per-ratio not per-direction and correctly keeps passing; expect W7 (printer-drivers + the FST/driver recognition-skip tail) to FALL sharply | no-change to the stop rule (a rising yield from entering new strata is expected forge-leg behavior; the corpus is multi-stratum) |
| 2026-06-28 | method | PASS-1 WAVE-7 (overlay REGENERATE — TWO MD header dialects in one wave) | the v4 fold-time REGENERATE met its 5th distinct staging shape AND a new wrinkle: the two MD-form pieces used DIFFERENT candidate-header dialects in the SAME wave — `gsos.drv.atrom` numbered its candidates `### N. \`pid\` — title` while `aug.videokeyboard` used `## CANDIDATE N — \`pid\` {level, form}`. A single MD parser (the wave-6 `parse_md_candidates`) reads only the latter; the former would have silently dropped all 10 atrom candidates (a SILENT-MISS, worse than a gate FAIL). The fix: the Reconcile carries a per-piece MD-parser registry (`MD_PARSERS[piece]`) so each MD dialect gets its matching extractor; both produced FAIL=0. CONFIRMS the regenerate-from-tags decision once more — the overlay synthesis is dialect-agnostic, but the candidate-EXTRACTION must be dialect-aware (a census-reconcile cross-check [staged count == emitted count] is what would catch a silent-miss; here the staged 12-atrom/9-videokeyboard counts matched the emitted 10/9 after the 2 atrom folds) | changed-method (the per-wave completeness-critic's census-reconcile [§3a.1] now explicitly guards against a SILENT candidate-EXTRACTION miss when a wave mixes MD header dialects — the staged-count==emitted-count check is the tripwire, and the MD parser is per-piece-dialect) |
| 2026-06-28 | process | PASS-1 WAVE-7 (PRIMS-PER-KLOC hard gate + LENS held at Reconcile) | the wave-6-escalated PRIMS-PER-KLOC hard gate (a LARGE piece with suspiciously-low prims/KLOC = under-walked, do NOT mark done) + the firmware/driver HW-BUS lens were honored at distill and CONFIRMED at Reconcile: `tb.printerdrivers` (2.6 MB across 12 driver build-units) correctly yielded a SMALL FOUNDING prim set (10) because the architecture is the SAME 6-file imager replicated ×4 modern + ×2 old + per-driver ESC/dialog DATA — a low prims/byte is the RIGHT yield here (the imaging TECHNIQUE set is small + shared, many occ-bumps), NOT an under-walk; the HW-bus lens still surfaced 3 bus-contract prims (PrDev contract, SCC-bypass, Cn00-card) a software-only lens would collapse. `gsos.drv.atrom` (9.3 KLOC ROM stack) yielded 10 under the firmware-bus lens incl. the 2 wave-6 DEFERRED gaps a software-net walk skipped. The big-piece-few-prims red flag did NOT fire (printerdrivers' low ratio is the replicated-architecture case the gate explicitly exempts: same technique set × many drivers) | no-change to the prims-per-KLOC gate (it fired correctly — it distinguishes a replicated-architecture low-ratio [exempt] from an under-walk low-ratio [blocked]; the printerdrivers case sharpened the exemption: replicated-build-units sharing one technique set is NOT an under-walk) |
| 2026-06-28 | method | PASS-1 WAVE-7 (yield/saturation) | the YIELD ratio FELL as predicted: W6/W5 = 1.25 → W7/W6 = 151/198 = **0.76**. The wave-6 four-stratum bump (card-firmware/network/crypto/desktop-shell) is now exhausting — the wave-7 printer/FST/driver pieces recognition-skipped heavily against the now-distilled disk/transport/dispatcher/imaging roots (pascal-FST 18 occ-bumps, unidisk 9, atrom 8, monitor/sound CDEV consumer-skips). Print/raster-imaging OPENED one genuinely new FOUNDING root (dither/colorsep/RLE/band) which kept W7 from collapsing further; the descent resumed post-stratum-entry, the multi-stratum convergence shape holding. Still WELL above the 0.15 stop threshold (39 pending: the remaining CDEVs, the AppleShare-CD FST tail, the misc apps), so PASS-1 continues; the saturation gate has not fired | no-change to the stop rule (it fired correctly: keep passing; the falling yield post-bump is the expected convergence signal — refinement-rate this wave ≈ 0, only the census-reconcile silent-miss guard + the prims-per-KLOC exemption sharpening landed, both critic-mechanics not distill-method changes) |

> Seeded with the refinements already landed across Phases 1–4 + the pilot. The log is the §2/§3a
> convergence instrument: when new rows stop landing (method-rate → 0) **and** process rows read
> `no-change` (process-rate → 0), the leg is forged.

---

## 5. Method changelog (the version bumps)

- **v1** (2026-06-27) — forged on the AppleShare-FST pilot. The 8-step per-piece loop; the
  compose-vs-distill ORIGINAL rule; the invariant-harvest-from-dated-fixes step; the Orchard overlay
  authored in DISTILL (step 2); the Rail-4 parallel-safe staging; the three-level self-improvement
  discipline.
- **v2** (2026-06-27) — the **outer multi-pass loop** formalized (§1a): the per-leg iterate-to-
  diminishing-returns loop with the YIELD metric (`new-prims + merges + resolved-xedges + gaps-closed
  + invariants-found`), the **differential recognition-skip** (unchanged pieces cost 0), the 3-part
  saturation stop rule (yield-ratio < 0.15 ∧ refinement-rate → 0 ∧ process-rate → 0), the max-pass
  backstop, and the **GS/OS-earns-the-most-passes** forge-leg rule. Paired with the ledger's §6 PER-PASS
  YIELD table (the convergence curve).
- **v3** (2026-06-27) — landed across PASS-1 WAVE-1 + WAVE-2. Folds: the **keep-guts-fold-evidence**
  cross-leg merge pattern (a GS/OS CDEF/WDEF/MDEF instance is kept AND its evidence folded into the
  unified Mac `defproc_dispatch` SPEC — now occ.7); **distill-time fence pre-conditioning** (a
  `defproc-bridge-feed` entry pre-sets `bridge: drawCntl(0)-only`; a `system-wide` entry pre-sets
  `owned_status: delegated`); the **EXHAUSTIVE bar** promoted to a standing §1 DISTILL step (extract
  EVERY primitive + full SPEC + completeness self-check); and the **per-wave completeness-critic** (§3a:
  census reconcile + cross-piece dedup + domain-coherence normalization + resolved-edge sweep) — the
  serial-Reconcile counterpart to the parallel read-only distill, where cross-piece merges land.
- **v4** (2026-06-27) — landed at PASS-1 WAVE-3. Folds the **fold-time overlay-normalization pass** into
  the §1 CURATE step: the single writer deterministically repairs the parallel distill's gate-invisible
  overlay defects (missing contract `freeze_hash`, incomplete `impl` gates, non-enum `install`/`owned_status`,
  mis-set `opt-in-enhancement`, the `system-wide`+`ported-A` downgrade) and extends domain-coherence with
  `fs`→`io`, so all NEW entries PASS the gate without hand-patching. Validated on WAVE-3 (37/85 entries
  normalized → FAIL=0 + assemble-green). The WAVE-3 YIELD turned over (W3/W2 = 0.80, falling).
  **WAVE-NEXT (wave 4) MECHANICS hardening**: the normalization is now a full overlay **REGENERATE**
  (block-style from the TAGS line + extracted authored scalars), not a per-defect patch — because the
  parallel distill authored **flow-style YAML** (`role: { … }`, `abi: { freeze_hash: … }`) the line-based
  validator cannot parse at all (108 FAILs → 0 after regenerate). Robust to ANY authored overlay style.
  The WAVE-4 YIELD ROSE (W4/W3 = 1.29) — not drift but entry into a new technique stratum (firmware/audio/
  FP), opening 2 FOUNDING families (`glu_register_port`, `softfloat_engine`); the stop rule is per-ratio,
  not per-direction, and correctly kept passing.
  **WAVE-NEXT-2 (wave 5) validation**: the REGENERATE mechanic met a THIRD authored overlay shape
  (overlay-in-prose `.md`, alongside wave-4's flow-style and wave-3's partial-block) and still produced
  FAIL=0 across all 71 — confirming regenerate-from-tags is shape-agnostic by construction (a patch
  approach would need one parser per shape). The per-wave completeness-critic's CROSS-PIECE dedup fired at
  its worst case (3 parallel audio distillers named the SAME 6 techniques 3 different ways → 6 merges to one
  canonical each); the critic gained a **same-family pre-scan** heuristic (when ≥3 pieces of one obvious
  family are in a wave, pre-scan their candidate IDs for the same-technique-different-name pattern before
  per-piece folding, so the canonical-name choice is made once). The WAVE-5 YIELD FELL to W5/W4 = 0.84 —
  the firmware/audio floor opened in wave 4 now exhausting, the descent resumed post-stratum-entry.
  **WAVE-NEXT-3 (wave 6) validation + two MECHANICS folds**: the REGENERATE met a 4th mixed staging set
  (specText + JSON-dict-`overlay` + prose-`.md`) and still produced FAIL=0 across all 101 — but two new
  defect classes surfaced: (1) an authored `dual_surface` that TRIPS a compat fence (`defproc-bridge-feed`/
  `opt-in-enhancement` over-claimed on plain HI pieces) → the regenerate's scalar-preservation now allow-lists
  only fence-safe `dual_surface` values, snapping over-claims to `functional-own` at synthesis; (2) the
  §3a.2 cross-piece dedup fired ACROSS DOMAINS for the first time (DES distilled as both `prim.io.*` and
  `prim.math.*`) → the dedup pre-scan now matches on leaf-name-across-domains and resolves the canonical
  domain by technique nature (cipher → `math/`). Domain-coherence also normalized a NEW `prim.net.*` prefix
  (the AppleTalk network family, 7 prims) → `prim.io.*` (the transport bucket; no taxonomy churn, mirroring
  `fs`→`io`). The WAVE-6 YIELD ROSE to W6/W5 = 1.25 — entry into FOUR new strata (card-firmware/network/
  crypto/desktop-shell), the multi-stratum shape that mirrors W4; the stop rule (per-ratio) kept passing.
  **WAVE-7 validation + a census-reconcile silent-miss guard**: the REGENERATE met its 5th staging shape
  (printer JSON-block + unidisk/adu `specText`+`overlay`-string + etalk flat-`orchard_overlay`-in-spec-dict)
  AND, for the first time, TWO distinct MD candidate-header dialects in ONE wave (`gsos.drv.atrom`
  `### N. \`pid\`` vs `aug.videokeyboard` `## CANDIDATE N — \`pid\` {…}`). The overlay synthesis stayed
  dialect-agnostic (regenerate-from-tags), but the candidate-EXTRACTION had to become dialect-aware (a
  per-piece MD-parser registry) — a single parser would SILENTLY drop the other dialect's candidates
  (worse than a gate FAIL). So the per-wave completeness-critic's census-reconcile (§3a.1) now explicitly
  guards a silent extraction miss: staged-count == emitted-count is the tripwire (atrom 12→10-after-2-folds,
  videokeyboard 9→9). The regenerate's `defproc-bridge-feed` scalar-snap fired on `qd_bottleproc_capture`
  (a fence-safe drawCntl(0)-only bridge for the GS/OS-native ADR-0007 draw-skin precedent). The
  prims-per-KLOC HARD gate was confirmed: `tb.printerdrivers`' low prims/byte is the REPLICATED-ARCHITECTURE
  exemption (one 6-file imager × 4 modern + × 2 old + per-driver DATA — a shared technique set), NOT an
  under-walk. All 68 PASS (FAIL=0) + assemble-green + golden-neutral + owned-redrawn (0.4-3.2%). The WAVE-7
  YIELD FELL to W7/W6 = 151/198 = **0.76** — the four-stratum bump exhausting, the printer/FST/driver
  recognition-skip tail landing; still above 0.15 so PASS-1 continues.
- **Next bump (v5)** lands when the OUTER differential PASS-2 surfaces a refinement (e.g. a recognition-skip
  rule the differential pass needs that the first walk did not), OR when a wave's YIELD finally falls below
  the 0.15 stop threshold (forcing the saturation-gate-to-leg-2 logic to run for the first time).

---

*Rail 6 satisfied: the method is versioned (v1, with a changelog + a v2 trigger); the refinement log
is the live convergence instrument (refinement-rate → 0); and the PROCESS self-improvement discipline
is captured at all three levels (entry → method → process) with the phase-gate + periodic
reevaluation cadence and its own convergence signal (process-rate → 0).*
