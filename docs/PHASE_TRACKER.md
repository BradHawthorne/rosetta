# Annotation Program — Phase Tracker

Progress-discipline document for Rosetta's **owned annotation corpus** — the
re-authored reference documentation and recovered-source annotations that back
`romiigs`, the toolchain reference, and the CIDAR source-recovery loop.

> **Scope.** This file tracks the *owned, public* annotation surfaces that live
> in this repository. It does **not** enumerate or plan work against any
> external vendor source distribution; the recovered material is produced by the
> toolchain's own disassembly / recovery pipeline (`deasmiigs`, CIDAR) and
> re-authored from facts (addresses, ABIs, tool numbers), never copied.

> **This is a discipline doc, not the progress ledger.** For canonical,
> re-measured status use:
> - [`STATUS.md`](STATUS.md) — current-state snapshot (tools, tests, pipeline)
> - `internal/AUDIT_REMEDIATION.md` — active
>   gap / remediation backlog
>
> When this file and either of those disagree, they win — re-measure and correct
> here.

Aligned with the `STATUS.md` snapshot (2026-07-13); product version `3.0.0`. The
annotation-record schema is versioned independently (`1.0`, see
[`design/PASS2_ANNOTATION_SCHEMA.md`](design/PASS2_ANNOTATION_SCHEMA.md)).

---

## The annotation model (two passes)

Annotation is a **two-pass** program layered on the recovery pipeline. Pass 1 is
mechanical and shipping; Pass 2 is the LLM refinement layer whose format is
specified but whose output tree is not yet populated.

```
   input OMF / ROM slice
          │
          ▼
   ┌──────────────────┐   deasmiigs (CIDAR) — SHIPPING
   │  Pass 1           │   multi-pass mechanical recovery:
   │  mechanical       │   CFG · patterns · naming · equates ·
   │  recovery         │   typed data · call/data graph (.dproj)
   └───────┬──────────┘
           │  recovered .s  +  .dproj sidecar (heuristic, never a source lookup)
           ▼
   ┌──────────────────┐   max-reasoning LLM — PLANNED (not yet populated)
   │  Pass 2           │   reads Pass 1 output + owned platform references,
   │  LLM refinement   │   emits per-function records → <module>.pass2.json
   └───────┬──────────┘
           │
           ▼
   consumers:  humans · romiigs RAG · downstream tooling · CIDAR tuning corpus
```

Two annotation *forms* share this program:

| Form | Standard | Where | State |
|------|----------|-------|-------|
| Prose, 13-dimension | [`ANNOTATION_TEMPLATE.md`](ANNOTATION_TEMPLATE.md) | Owned reference corpus (`docs/api/**`, `docs/rom/**`) | **Present**, in-tree |
| Per-function JSON | [`design/PASS2_ANNOTATION_SCHEMA.md`](design/PASS2_ANNOTATION_SCHEMA.md) | `docs/annotated/` (Pass 2 output) | **Planned** — schema ready, tree not yet populated |

The two forms are complementary: the 13-dimension template governs
human-readable subsystem write-ups; the Pass 2 schema is the machine-readable,
per-function record that forces every claim to carry a citation and a confidence
grade, and that feeds CIDAR's heuristic-tuning corpus.

---

## Owned corpus organization (two views, one truth)

The authoritative layout is defined in
[`rom/ORGANIZATION.md`](rom/ORGANIZATION.md); it is summarized here, not
duplicated (to avoid drift):

- **Subsystem-oriented owned reference** — deep annotation + AI context:
  - `docs/api/toolbox/*.md` — toolbox function reference
    ([INDEX](api/toolbox/INDEX.md))
  - `docs/api/gsos/**/*.md` — owned GS/OS documentation (GS.OS)
  - `docs/rom/bank_ff/**/*.md` — Bank `$FF` firmware components
- **Bank-oriented reference** — address/region lookup for `romiigs`:
  - `docs/rom/bank_fc` · `bank_fd` · `bank_fe` · `bank_ff`
    (see the ROM [MASTER_INDEX](rom/MASTER_INDEX.md))

Canonical bank ↔ component membership (`$FC`/`$FD`/`$FE`/`$FF`) is fixed by
`rom/ORGANIZATION.md` against the `romiigs` docs loader and the bank-definition
JSONs; consult that document rather than re-deriving it here.

---

## Status by surface (proven vs planned)

| Surface | Implementation | State |
|---------|----------------|-------|
| CIDAR Pass 1 (`deasmiigs`) | 51-module multi-pass recovery; quality reports; BLOAD/memory xref; round-trip compare | **Shipping.** Validated on 10 real Apple II binaries at 5/5 with byte-identical round-trip (see `STATUS.md`). Regression corpus is synthetic-first with a growing real-title set. |
| Owned reference corpus | 13-dimension prose annotations under `docs/api/**` and `docs/rom/**`; consumed by `romiigs` RAG | **Present** in-tree; coverage is partial and being enhanced (toolbox comprehensive; GS/OS work-in-progress — see `STATUS.md`). |
| CIDAR tuning loop | `scripts/differential/cidar_accuracy.py` scores Pass 1 names vs a reference build as a **training signal only** (never copied into output) | **Active** where a reference build exists; backlog in [`design/CIDAR_TUNING_BACKLOG.md`](design/CIDAR_TUNING_BACKLOG.md). |
| LLM Pass 2 (`docs/annotated/`) | Per-function `<module>.pass2.json` records per the annotation schema | **Planned** — schema `1.0` ready; output tree not yet populated. |

Precise, re-measured coverage numbers are **not** tracked in this file; they live
in `STATUS.md` and the remediation backlog, which are re-measured against the
tree.

---

## Completion criteria

A surface (module, subsystem, or bank component) is **complete** only when:

1. Every file has an annotation in its target form.
2. Prose annotations follow the 13-dimension template exactly; per-function
   records validate against the Pass 2 schema.
3. Every applicable dimension is filled to academic depth (no decorative
   placeholders).
4. All cross-references resolve (links tested).
5. Known Issues captures any defect discovered during annotation.
6. Future Work Recommendations is filled if issues were discovered.
7. For Pass 2, the annotation passes the **cold-read test**: a reader familiar
   with 65816 + Apple IIgs generally, but not this code, can predict its
   register contract, memory touches, error paths, callers, and rationale from
   the annotation alone.

---

## Bug-discovery value

Annotation is a fresh-eyes code review of decades-old code. During annotation,
actively look for and record:

- Logic errors, race conditions, boundary/overflow issues
- Incomplete features and TODO residue
- Workarounds compensating for other defects
- Performance inefficiencies
- Undocumented limitations and behavior that diverges from documentation

Every discovered issue is high value: it becomes a roadmap entry for improving
the recovered/reimplemented code, and — where the annotation targets an owned
reimplementation — a defect to fix.

---

## Notes

- One unit at a time, full depth, verified before moving on. Depth beats breadth:
  a shallow pass over many files is worth less than one that survives the
  cold-read test.
- Pass 1 output is always heuristic-derived. Where a reference build exists, its
  symbol names are a **supervised training signal** for tuning, never a lookup
  that appears in output.
- Recovered names, structures, and rationale are re-authored from observable
  facts; provenance and confidence are recorded per the annotation schema.
