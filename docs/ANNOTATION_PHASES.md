# Annotation Phases

Rosetta recovers Apple IIgs source from binaries and annotates it in a
**two-pass pipeline**. This document is the canonical description of those
phases. (It replaces an earlier one-line redirect to an internal roadmap
that has since been removed; the content now lives here, self-contained.)

> **Scope note.** Annotation is organized by *pipeline pass*, not by
> source-subdirectory batch. An earlier campaign that sequenced annotation
> across operating-system source subdirectories has been retired along with
> the source tree it referenced; the pass model below is the current
> reference.

**Version anchoring.** The toolchain is version `3.0.0`. The Pass 2
annotation-record schema is versioned **independently** at `1.0` — a change
to one does not imply a change to the other. See
[`design/PASS2_ANNOTATION_SCHEMA.md`](design/PASS2_ANNOTATION_SCHEMA.md).

---

## The two passes at a glance

| Stage | Engine | Determinism | Status | Primary output |
|-------|--------|-------------|--------|----------------|
| **Pass 1** — mechanical recovery | `deasmiigs` (CIDAR), 51 C modules under `apps/deasmiigs/src/` | Deterministic, heuristic (no LLM by default) | **Shipping** | recovered `.s` + `.dproj` project sidecar |
| *(loop)* accuracy measurement | `scripts/differential/cidar_accuracy.py` | Deterministic | Runs **when a reference build is available** | per-module name-accuracy delta (training signal only) |
| **Pass 2** — LLM annotation | max-reasoning LLM | Non-deterministic; schema-validated | **Planned** (`DEBUG_ROADMAP` Iteration 9) — schema ready, output tree not yet populated | `<module>.pass2.json` (per the annotation schema) |

Pass 1 is fully mechanical and ships today. Pass 2 is a specified-but-not-yet-populated
refinement layer. The accuracy loop between them is a *discipline*, not a
shortcut: it scores Pass 1's heuristic names against reference names where a
reference exists, but those names are never copied into recovered output
(see [Cardinal discipline](#cardinal-discipline-heuristics-never-source-lookup)).

---

## Pipeline

```
   input OMF / binary
        │
        ▼  PASS 1  (mechanical — deterministic, heuristic; NEVER a source lookup)
 ┌────────────────────┐
 │  deasmiigs (CIDAR) │   65816 disassembly · function-boundary detection ·
 │                    │   name inference (loc_… / data_… / zp_lptr_… / *_Handler)
 └─────────┬──────────┘
           │  emits
           ├─────────────▶  recovered .s      (heuristic-annotated assembly)
           └─────────────▶  .dproj sidecar    (symbols · call_graph · data_edges)
                                   │
                                   │  (measurement — only when a reference build exists)
                                   ▼
                    scripts/differential/cidar_accuracy.py
                    scores Pass-1 names vs reference names
                    = TRAINING SIGNAL → CIDAR_TUNING_BACKLOG (CIDAR-TUNE-NNN)
                    (never copied into output)
                                   │
                                   ▼  PASS 2  (LLM refinement — PLANNED, Iteration 9)
 ┌───────────────────────────────────────┐
 │  max-reasoning LLM                     │  reads: recovered .s + .dproj
 │  reads owned platform refs:            │       + owned in-tree references
 │   api/gsos · api/toolbox · rom         │
 └─────────────────┬─────────────────────┘
                   │  emits (schema-validated)
                   ▼
        docs/annotated/<module>/<module>.pass2.json   (PLANNED output tree)
                   │
                   ▼
   consumers: humans · romiigs RAG · downstream tooling · CIDAR tuning corpus
```

---

## Pass 1 — Mechanical recovery (CIDAR)

**Engine:** `deasmiigs`, the CIDAR source-recovery tool (51 C modules under
`apps/deasmiigs/src/`, including the `disasm.c`, `name_inference.c`, and
`project.c` core). Deterministic and heuristic: **no LLM is involved in the
default recovery path.**

> **Opt-in AI assist (off by default).** `deasmiigs` also ships an off-by-default
> local-LLM assist (`--ai-name` / `--ai-describe`, backed by an Ollama server;
> `ai_assist.c` / `ollama.c` are unconditionally compiled but dormant unless a
> flag is passed). It is a separate, opt-in feature — distinct from the planned
> max-reasoning **Pass 2** below — and is never engaged in the default recovery
> path that this document's determinism claims describe.

For each input module CIDAR:

1. Disassembles 65816 code with mode (`M`/`X`) tracking.
2. Detects function boundaries (`RTS`/`RTL`/`RTI` and call targets).
3. Infers names from platform idioms — locals vs. globals, 24-bit
   zero-page long pointers, handler patterns, semantic soft-switch equates
   (each such rule is a `CIDAR-TUNE-NNN` heuristic; see
   [`design/CIDAR_TUNING_BACKLOG.md`](design/CIDAR_TUNING_BACKLOG.md)).
4. Emits two artifacts:
   - **recovered `.s`** — heuristic-annotated assembly, the primary
     human-readable Pass 2 input;
   - **`.dproj` sidecar** — structured symbols plus `call_graph` and
     `data_edges` arrays, so Pass 2 and downstream tooling read the graph
     without re-parsing the `.s`.

**Maturity:** shipping and regression-covered. Ten real Apple II binaries
currently recover at the top of the 5-point quality scale (see
[`STATUS.md`](STATUS.md), "CIDAR source-recovery status").

### Cardinal discipline: heuristics, never source lookup

CIDAR's output is heuristic-derived by default (unless the opt-in AI-assist is
enabled). Where a reference build
exists, its symbol names are used **only** as a supervised training signal
that `cidar_accuracy.py` scores (`matches ÷ total-named-symbols`, with
semantic-equate credit). Reference names are never emitted into the
recovered listing. This keeps recovered source provenance-clean — it is
inferred from the binary, not copied from any source.

---

## Accuracy loop (between passes)

`scripts/differential/cidar_accuracy.py` measures per-module name accuracy
against reference names when a reference build is available. Each landed
heuristic is then re-measured across **every** previously processed module
under a regression gate: no module's delta may go negative. Findings that
look pattern-generalizable (not one-offs) become new `CIDAR-TUNE-NNN`
entries. There is no automatic learning step — each tunable hand-encodes a
platform naming convention informed by the measured misses, so later
modules start from a stronger baseline as the rule set accumulates.

---

## Pass 2 — LLM annotation (planned)

**Status: specified, not yet populated.** The Pass 2 JSON schema is defined
in [`design/PASS2_ANNOTATION_SCHEMA.md`](design/PASS2_ANNOTATION_SCHEMA.md)
(schema version `1.0`); the `docs/annotated/` output tree does not yet
exist in the public tree. Rollout is scheduled as
[`design/DEBUG_ROADMAP.md`](design/DEBUG_ROADMAP.md) **Iteration 9**.

Per-module procedure (from the roadmap):

1. CIDAR Pass 1 auto-annotate (above).
2. Max-reasoning refinement (Pass 2) reads the recovered `.s`, the `.dproj`
   structured facts, and the **owned in-tree platform references** for the
   subsystem — `api/gsos/`, [`api/toolbox/`](api/toolbox/INDEX.md),
   and [`rom/`](rom/).
3. JSON schema validation of the emitted record.
4. Cross-reference against the owned GS/OS reference.
5. Commit each resulting `<module>.pass2.json`.

The unit of Pass 2 is **per-function**: one annotation record per labeled
subroutine / interrupt handler / entry point, each carrying a source
citation (file + line range) and a **per-field confidence** grade
(`high` / `medium` / `low` / `speculation`) so every claim about the code
either carries evidence or is explicitly marked as speculation.

**Acceptance — the cold-read test.** An annotation passes when a reader
familiar with the 65816 + IIgs generally, but not this specific code, can
predict from the annotation alone: register state at entry/exit, memory
touched, which error/edge conditions trigger which return paths, callers,
and the design rationale to at least "medium" confidence. If any of those
cannot be predicted, the module is not yet Pass-2-complete.

---

## Human-readable annotation standard (13 dimensions)

Distinct from the machine-readable Pass 2 schema, reference-documentation
annotations (the prose docs under `api/`, `rom/`, `hardware/`) follow the
13-dimension standard in
[`ANNOTATION_TEMPLATE.md`](ANNOTATION_TEMPLATE.md): How, Why, History,
Diagrams, Dependencies, Dependents, Hardware, Memory Model, Error Paths,
Compatibility, External Refs, Known Issues, Modern Notes. The two forms
share intent (evidence-backed, cold-read-testable) but differ in medium:
Pass 2 emits structured JSON for tooling and RAG; the 13-dimension template
produces human-facing Markdown reference pages.

---

## Proven vs. planned

| Capability | State | Evidence |
|-----------|-------|----------|
| Mechanical disassembly + name inference (Pass 1) | **Proven / shipping** | `deasmiigs` (51 modules); regression corpus; 10 real binaries at 5/5 (`STATUS.md`) |
| `.dproj` call-graph / data-edge sidecar | **Proven / shipping** | `CIDAR-TUNE-006` emits `call_graph` + `data_edges`; loaded by `deasmiigs --pcode-project` (`apps/deasmiigs/src/main.c`), schema regression-covered by `apps/deasmiigs/tests/test_dproj_format.py` (Pass 2 / romiigs RAG consumers planned) |
| Ground-truth accuracy measurement | **Proven** (runs when a reference build is present) | `scripts/differential/cidar_accuracy.py` |
| Heuristic-tuning regression gate | **Proven** | `design/CIDAR_TUNING_BACKLOG.md` measurement protocol |
| Pass 2 annotation-record schema | **Specified** (schema `1.0`) | `design/PASS2_ANNOTATION_SCHEMA.md` |
| Pass 2 population (`docs/annotated/`) | **Planned — not started** | `DEBUG_ROADMAP` Iteration 9; success criterion #7 still `⏳` |
| Annotations-as-validation | **Not yet operationalized** | `DEBUG_ROADMAP` current-state section |

---

## Cross-references

| Document | Role |
|----------|------|
| [`design/PASS2_ANNOTATION_SCHEMA.md`](design/PASS2_ANNOTATION_SCHEMA.md) | Pass 2 per-function JSON schema (v1.0) and cold-read test |
| [`design/DEBUG_ROADMAP.md`](design/DEBUG_ROADMAP.md) | Iteration 9 defines the Pass 2 rollout and `docs/annotated/` target |
| [`design/CIDAR_TUNING_BACKLOG.md`](design/CIDAR_TUNING_BACKLOG.md) | `CIDAR-TUNE-NNN` heuristics fed by the accuracy loop |
| [`ANNOTATION_TEMPLATE.md`](ANNOTATION_TEMPLATE.md) | 13-dimension human-readable annotation standard |
| [`REASSEMBLY_PIPELINE.md`](REASSEMBLY_PIPELINE.md) | End-to-end ROM recover → edit → reassemble → verify workflow |
| [`STATUS.md`](STATUS.md) | Canonical current-state snapshot (CIDAR maturity, version) |
