# CIDAR Curation Methodology — the reasoning-driven ingest

The first bound real-primitive experiment is recorded in
[`system/blockmove-evidence-20261016.md`](system/blockmove-evidence-20261016.md).
It retains the compact library reference and a measured experimental
specialization with explicit speed/size conditions. No automatic library
promotion or hardware result follows from the emulator pilot.

**The library is CURATED, not accumulated.** It must get *better*, not just *bigger*, and stay
*self-organized*. Every candidate primitive surfaced by the DISTILL track of `/cidar` runs through this
procedure — a tiny `/decide` per primitive. It is invoked **DURING** `/cidar` (transparent, parallel),
**never** as a separate user command.

This procedure is the discipline that keeps the [[CIDAR Primitive Library]] self-improving +
self-organizing. It is `/decide`-grade: classification → reasoning → act → housekeep → recorded rationale
(audit trail).

---

## Two layers — what a candidate IS (see INDEX.md + ADR-0001)

Every entry is **{canonical SPEC + zero-or-more best-fit impls}**, tagged `{level, form}`. The thing that
crosses the 68k→65816 ISA gap is the **understanding**, so the **SPEC is always the first deliverable**;
the impl is chosen by level:

- `level: kernel` (hot/low-level) → `form: asm` (asmiigs macro, hand-authored from the spec; 68k = ref only).
- `level: structural | manager` → `form: c` (cciigs, default — back-end + defproc capability live there) or
  `form: pascal` (pciigs, when the primitive is an IM-shaped record/interface cleaner in Pascal). Either
  bridges to the toolbox via the **pascal ABI** (callee-pops, L→R; `pascal` keyword + `__saveds`).
- `level: hi-behavior` (Mac defproc/theme/region-clip) → `form: c` defproc, OR **`spec-only` first**
  (the SPEC is the deliverable; impl filled ON DEMAND when Orchard needs it callable).

The 5-way `/decide` below **reasons PER-FORM** (the SPEC and each impl form are judged separately), and a
Mac **SPEC** + a GS/OS **IMPL** of the SAME behavior **CONVERGE/MERGE** into one owned primitive — the
**cross-leg merge** (step 2/3). That merge is Orchard assembling itself (Mac HI behavior × GS/OS guts) and
must fall out of normal housekeeping.

## The per-primitive loop: RETRIEVE → REASON → ACT → HOUSEKEEP → RECORD

### 0. EXTRACT (free feedstock — no re-analysis)
The recovery already understood the routine. Lift the candidate from the *understanding*, not by
re-reading bytes: the recognized technique label ("block move", "shift-add multiply", "WDEF dispatch"),
its signature (the fingerprint idiom), its provenance (program/leg + address), AND its **{level}** (kernel
/ structural / manager / hi-behavior) which determines the best-fit **{form}**. The DISTILL track reads the
analysis JSON `functions`/`patterns`/`loops` + the academic header the Enrich track wrote. For a **Mac-leg
behavior** candidate (68k source whose value is logic, not portable code) the candidate is the **SPEC** —
distill the algorithm/data-model/invariants, default `form: spec-only`.

### 1. RETRIEVE similar
Look up the candidate's signature against:
- the **catalog** (`INDEX.md` Signature column) — existing canonical primitives,
- the **hand-authored stdlib** (`stdlib/util`, `string`, `math`, `graphics`, …) — a convenience may
  already cover it.
Return the closest match (or "no match").

### 2. REASON — the five-way `/decide` (best-version-wins)
Classify the candidate against the retrieved match:

| Decision | Condition | Action in step 3 |
|----------|-----------|-------------------|
| **UNIQUE** | no match in catalog or stdlib | ADD a new canonical entry |
| **BETTER** | improves a declared objective under comparable contract, target and workload conditions, with supporting evidence | UPGRADE the applicable variant; retain useful tradeoff variants and old evidence under the measured-refinement rules below |
| **MERGEABLE** | matches ≥1 entry as a *variant* of one technique (differs only by a parameter: width, direction, page-vs-byte) | FOLD the variants into ONE parameterized canonical macro; the variants become parameters |
| **IMPROVABLE** | canonical is adequate but the candidate reveals a doc gap, an untested edge, or a generality the doc should note | REFINE the existing entry (doc, edge-cases, signature, an added test) — do not duplicate |
| **REDUNDANT** | equivalent contract and no useful new form or measured tradeoff under the declared conditions | REJECT the duplicate, but **bump occurrence-count + add provenance/ancestry** (prevalence is not quality) |

Record the *evidence* for the decision (which signature fields matched; why better/worse).

**Reason PER-FORM, not per-entry.** The SPEC layer and each impl `form` are judged separately. A candidate
can be REDUNDANT *as a SPEC* (we already understand the technique) yet UNIQUE *as a new impl form* (we have
the spec but no callable artifact at that level yet) — in which case you ADD the impl under the existing
entry and tag the new `form`. Likewise BETTER applies per-form (a cleaner asm kernel replaces the asm
impl where the measured-refinement criteria support replacement, retaining useful
asm tradeoffs and leaving the SPEC + the C impl untouched).

**Cross-leg spec↔impl merge (Orchard assembling itself).** A special MERGEABLE case: a Mac-leg **SPEC**
(e.g. `prim.hi.*` defproc/theme behavior, often `spec-only`) and a GS/OS-leg **IMPL** of the *same
behavior* are recognized as one technique. FOLD them into ONE owned primitive: **unify the SPEC** (the Mac
behavior understanding becomes the canonical spec) and **keep the best impl** (the GS/OS asm/C artifact
becomes its LAYER-2 form; flip `form` from `spec-only`). This is how Mac HI behavior × GS/OS guts converge
into one Orchard primitive — and it is normal housekeeping, not a special command.

### 3. ACT (owned-redrawn only — write the SPEC layer first, then the best-fit impl)
- **ADD / BETTER / MERGE**: first author/refresh the **CANONICAL SPEC** (LAYER 1, language-neutral:
  ALGORITHM / DATA MODEL / INVARIANTS / EVIDENCE / PROVENANCE) — co-located in the macro header for an asm
  kernel, or a standalone `<domain>/<name>.spec.md` for a spec-primary (Mac-leg) entry. Then author the
  **best-fit impl** per the form-by-level mapping:
  - `asm` (kernel) → the clean parameterized macro (`MACRO`/`&lab`/`&params`/`@locals`/`MEND`; header
    carries/links the SPEC + INPUT/OUTPUT/CLOBBERS). Add a `tests/` assembly + double-expansion case.
  - `c` / `pascal` (structural/manager/hi) → the cciigs `.c` (default; `pascal`/`__saveds` for toolbox) or
    pciigs `.p` (IM-shaped record), authored from the SPEC; note how it is exercised.
  - `spec-only` (Mac behavior, no impl yet) → write the SPEC only; the impl is filled ON DEMAND.
  Everything understood + redrawn, **never byte-copied** (classic-IP-fair-game corpus → owned IP; Mac
  behavior specs describe the technique, no Apple code copied).
- **IMPROVE**: edit the existing spec/macro/impl/test in place (the relevant layer).
- **CROSS-LEG MERGE**: unify the spec, attach the kept impl as its `form`, retire the loser's artifact.
- **REDUNDANT**: touch only the catalog row (occurrence + provenance).

### 4. HOUSEKEEP — at EVERY step (this is what self-organizes the library)
After the act, before recording:
- **Update the taxonomy/index**: add/move the `INDEX.md` row WITH its `{level, form}` tags (and the Level +
  Form columns); place the spec/impl in the right domain folder (`hi/` for Mac HI behavior).
- **Consolidate** any near-duplicates the candidate surfaced — INCLUDING the **cross-leg** case (a Mac SPEC
  + a GS/OS impl of one behavior → one entry, spec unified, best impl kept). This is the no-near-duplicates
  invariant operating across legs.
- **Refine docs + naming**: keep the `_Verb...` naming + INPUT/OUTPUT/CLOBBERS uniform for asm; keep the
  SPEC sections (ALGORITHM/DATA MODEL/INVARIANTS/EVIDENCE/PROVENANCE) uniform; tighten a thin doc.
- **Prune** dead/superseded entries (a replaced canonical's stale form; a retired loser of a cross-leg
  merge; an empty domain note).
- **Re-thread the master include** (`primitives.macros.asm`) for any `asm` form, and re-run the assembly
  test so the library always builds (`spec-only`/`c`/`pascal`-only entries add no asm to include).

### 5. RECORD rationale (audit trail)
Append a line to `CURATION-LOG.md`: candidate id, retrieved match, the decision (UNIQUE/BETTER/MERGE/
IMPROVE/REDUNDANT), the evidence, the act taken, the housekeeping done. This is the durable reasoning
trail — the library's "why," not just its "what."

---

## Invariants this procedure enforces
- **best-version-wins under named conditions** (step 2 BETTER) — retain useful measured tradeoffs; language form alone does not define the winner.
- **no redundant canonicals** (step 2 MERGE + step 4 consolidate) — unify equivalent contracts while retaining useful specialized implementations.
- **coherent taxonomy** (step 4) — domains, naming, signatures stay self-organized; prune dead entries.
- **provenance + occurrence tracked** (steps 3/5; REDUNDANT bumps the count) — frequency is signal.
- **owned-redrawn only** (step 3) — no byte-copy; understood + redrawn (Mac specs describe the technique).
- **library + stdlib dedup** (step 1) — never re-add what a hand-authored convenience already covers.
- **two-layer + per-form reasoning** (the SPEC crosses the ISA gap; the impl is best-fit by level) — and
  **cross-leg convergence** (Mac SPEC × GS/OS IMPL → one owned primitive = Orchard assembling itself).

## Measured refinement and promotion (owner direction, 2026-10-16)

The archive is evidence about mechanisms and constraints, not a catalogue of
optimal implementations. A thousand occurrences can be one inherited design
or period boilerplate. Keep occurrence, release/patch lineage and independent
behavioral witnesses separate; none substitutes for correctness or efficiency
evidence. The programme-wide contract is
[`docs/SHARED_FOUNDATION.md`](../../docs/SHARED_FOUNDATION.md#corpus-informed-architectural-refinement-owner-direction-2026-10-16).

**Interpret "best-version-wins" per contract, target and objective.** Keep one
canonical behavioral specification where the contracts truly agree, with
multiple implementation variants when useful. Language form alone is not a
selection boundary: two asm implementations may trade bytes against latency,
ROMability, reentrancy or interrupt responsiveness. Retain variants for which
no other validated variant is at least as good on every declared objective and
better on one, under comparable conditions. If workloads, assumptions or
measurements differ, leave the variants incomparable. A new edge-case result
can reopen a previous BETTER, REDUNDANT or MERGEABLE decision.

The five-way curation loop applies to agent-synthesized candidates as well as
recognized historical forms. Agents should question algorithm choice, repeated
copies/conversions, data representation, bank transitions, setup/teardown and
cross-routine redundancy. Fuse mechanisms only when the composed contract and
its preconditions remain explicit; split responsibilities when that exposes a
more useful independently testable primitive. Similar code is not sufficient
evidence of equivalent contracts. Preserve historical references and previous
decision evidence when a candidate supersedes a form.

Before promoting an implementation as a measured improvement, record:

1. **Identity and claim.** Primitive/spec revision, candidate and reference
   artifacts/digests, source/binary provenance and ancestry, tool/build identity,
   loaded mapping and the specific behavioral and efficiency claim. Preserve
   source-to-emitted-code evidence where available; an inferred name is not a
   proven source binding.
2. **Contract and conditions.** Inputs/outputs, error and side-effect behavior,
   ABI/clobbers, CPU/register mode, overlap/aliasing, placement/bank boundaries,
   lifetimes and interrupt/reentrancy requirements as applicable. Explain which
   historical constraints still bind on the target machine.
3. **Independent behavioral evidence.** Execute a genuine reference and the
   candidate where available, add independently specified results and boundaries,
   poison result storage, and demonstrate a plausible wrong implementation or
   expectation fails. Reference agreement alone can preserve a shared defect;
   classify intentional corrections explicitly. An oracle skeleton, successful
   assembly or a completion receipt is not a conformance result.
4. **Comparable measurements.** Name machine/configuration, workload/input
   distribution, initial conditions, measurement span and clock domains. Record
   cycles, instructions, code/data bytes and relevant stack/heap/I/O/latency
   effects; expose unavailable channels. Keep guest cost separate from host
   observation overhead. Report observed best/worst cases as observations;
   claim a floor, ceiling or optimum only with evidence bounding the stated
   domain. Emulator results and physical-IIgs results are distinct witnesses.
5. **Critique and feedback.** Preserve failures, counterexamples, untested paths,
   coverage/retention limits and rejected alternatives. Revalidate affected
   compositions and prior workloads; use held-out workloads/independent families
   when claiming generality. Return corrections to the SPEC, curation rationale
   and existing gap-debt ledger rather than accumulating an unconsumed log.

Distilled, implemented, behaviorally validated, measured and hardware-validated
are separate evidence states. Future tooling should join their records by
versioned identity; this section defines promotion review, not a newly
implemented schema, selection engine or automatic learning system. The
paired next integration slices are tracked in the existing
`ACCEPTANCE_QUEUE.md`.

## Transparency contract
The user invokes only `/cidar`. The library grows automatically as a **byproduct**. The recovery output
(the enhanced `.s` + its byte-identical round-trip) is **UNAFFECTED** — DISTILL reads the understanding
and writes the library; it never touches the recovered `.s` bytes. See `.claude/commands/cidar.md` Phase 4D.
