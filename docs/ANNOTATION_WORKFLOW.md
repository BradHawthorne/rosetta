# Annotation Workflow

How recovered Apple IIgs machine code becomes structured, evidence-bearing
annotations in the Rosetta toolchain. This document is the entry point; the
record formats and heuristic backlog it references are canonical elsewhere
(links at the end).

> Scope: annotation covers *recovered* code — disassembly produced by the
> toolchain from ROM images and OMF binaries — not verbatim third-party
> source. Every annotation claim is derived from the recovered bytes plus
> owned in-tree platform references; reference symbol names, where a
> reference build exists, are a measurement signal only and are never
> copied into annotation output (see *Provenance discipline* below).

---

## Two annotation surfaces

The toolchain produces annotations through two independent paths that share
the same provenance discipline but serve different consumers:

| Surface | Tool | Consumer | Status |
|---------|------|----------|--------|
| **A. Source-recovery annotation** (two-pass, structured) | `deasmiigs` (CIDAR) + LLM | humans, RAG, tooling, CIDAR tuning corpus | Pass 1 + optional LLM enrichment shipping; Pass 2 records planned |
| **B. Interactive ROM annotation** (per-instruction comments) | `romiigs` + Ollama | ROM Explorer users, `romiigs` docs tab | Shipping (GUI) |

Both are *annotation* in the sense of attaching human-meaningful,
verifiable explanation to opcode-level output. Surface A is the canonical,
schema-validated form intended for durable documentation; Surface B is the
interactive, exploratory form inside the `romiigs` ROM Explorer.

---

## Surface A — CIDAR two-pass source-recovery annotation

`deasmiigs` is the source-recovery engine, internally named **CIDAR**
(Context-Informed Disassembly and Automated Recovery). It is a 51-module
C11 engine (`apps/deasmiigs/src/`). Annotation is a two-pass architecture:

```
   input OMF / ROM slice
        │
        ▼
  ┌─────────────────────────────────────────────┐
  │  Pass 1 — CIDAR (deasmiigs)   [SHIPPING]     │
  │  deterministic core + opt-in LLM naming      │
  │   • flow tracing + CFG + reaching defs       │
  │   • hardware/ROM/zero-page equate substitution│
  │   • pattern-based name inference             │
  │   • string / jump-table / data typing        │
  └───────────────┬──────────────────────────────┘
                  │  emits
                  ├─▶  recovered  <module>.s     (heuristic-annotated assembly)
                  └─▶  <module>.dproj sidecar    (symbols, call_graph, data_edges)
                  │
                  │   (measurement only, when a reference build exists)
                  ▼
        scripts/differential/cidar_accuracy.py
        scores Pass-1 names vs reference names
        = TRAINING SIGNAL, never copied into output
                  │
                  ▼
  ┌─────────────────────────────────────────────┐
  │  Pass 2 — max-reasoning LLM     [PLANNED]    │
  │  reads .s + .dproj + owned platform refs     │
  │  emits <module>.pass2.json (schema v1.0)     │
  └───────────────┬──────────────────────────────┘
                  │
                  ▼
        docs/annotated/<module>/<module>.pass2.json   [PLANNED tree]
        consumers: humans · romiigs RAG · tooling · CIDAR tuning corpus
```

### Pass 1 — mechanical (shipping)

Pass 1's core is fully deterministic and heuristic and does **not** invoke
an LLM; an optional inline enrichment (`--ai-name` / `--ai-describe`, via a
local Ollama model — `apps/deasmiigs/src/ai_assist.c`, Sprint 8.1) can
additionally layer LLM-suggested function names and descriptions onto that
output. The deterministic core disassembles the input, traces control flow,
builds a CFG, resolves reaching definitions, substitutes hardware / ROM /
zero-page / constant equates, infers function names from access patterns and
call/callee propagation, and types data regions (strings, jump tables,
pointer tables). It emits two artifacts:

- **`<module>.s`** — the recovered assembly, already heuristic-annotated
  (named labels, grouped `EQU` blocks, typed data directives, function
  summaries, branch-condition comments). This is the primary human-readable
  Pass 2 input.
- **`<module>.dproj`** — a structured sidecar carrying the symbol table plus
  the `call_graph` and `data_edges` arrays, so Pass 2 and downstream tooling
  read the program graph without re-parsing the assembly.

Pass 1 is validated by round-trip: disassemble → reassemble with `asmiigs`
→ extract the OMF `LCONST` → binary-compare against the original. This
round-trip discipline is what keeps recovery honest; it is exercised across
the tracked recovery corpus.

### Pass 2 — LLM refinement (planned)

Pass 2 refines Pass 1 output into the canonical per-function annotation
record defined by [`design/PASS2_ANNOTATION_SCHEMA.md`](design/PASS2_ANNOTATION_SCHEMA.md).
A max-reasoning LLM reads the recovered `.s`, the `.dproj` structured facts,
and the **owned** in-tree platform references — the re-authored toolbox and
GS/OS references under [`api/toolbox/`](api/toolbox/INDEX.md) and
`api/gsos/`, and the ROM references under [`rom/`](rom/) — and
emits one annotation record per function.

Each record carries, per function: `purpose`, `algorithm` (how, not what),
`why_this_way`, register-level `inputs`/`outputs`, `preconditions` /
`postconditions`, `side_effects`, enumerated `failure_modes`, `invariants`,
`cross_references`, optional `historical_context` and `modernization_notes`,
and — critically — a per-field **`confidence`** (`high` / `medium` / `low` /
`speculation`). The schema *forces* every claim to carry either a
source-citation anchor or an explicit confidence marker, so speculation can
never masquerade as fact.

**Status:** the schema is version 1.0 and ready; the `docs/annotated/`
output tree is **not yet populated**. Pass 2 rollout is scheduled as
Iteration 9 in [`design/DEBUG_ROADMAP.md`](design/DEBUG_ROADMAP.md). Until
then, Surface A ships its deterministic Pass-1 core plus the optional inline
LLM enrichment (`--ai-name` / `--ai-describe`); only the structured
`pass2.json` schema records remain planned.

### The accuracy loop (measurement, not a shortcut)

When a reference build is available for a recovered module,
`scripts/differential/cidar_accuracy.py` scores Pass 1's inferred symbol
names against the reference names to produce a per-module accuracy number.
That number is a **training signal** that drives CIDAR heuristic tuning
(tracked in [`design/CIDAR_TUNING_BACKLOG.md`](design/CIDAR_TUNING_BACKLOG.md));
the reference names themselves never appear in recovered output or in
annotations. This is the line between measurement and copying, and it is
enforced by construction: Pass 1 has no reference-name lookup path.

---

## Surface B — romiigs interactive AI annotation

`romiigs` is the PySide6 ROM Explorer. Its AI annotation flow runs a local
LLM (Ollama) over a disassembled ROM to attach per-instruction "why, not
what" comments, function summaries, and block-level descriptions, reviewable
in the editor UI.

```
  ROM image ──▶ romiigs disassembler ──▶ AI annotation (Ollama) ──▶ review UI
   (bin)         DisasmLine objects       address → comment           accept/edit
                                          function summaries
                                                │
                                                ▼
                             ~/.romiigs/ai_annotations/{md5_hex}.json
                             session checkpoints: .../checkpoints/{session_id}.json
```

Annotations are persisted as JSON keyed by ROM checksum under
`~/.romiigs/ai_annotations/`, so they survive across sessions and follow the
ROM rather than a workspace. This surface is the exploratory front end;
findings judged durable can be promoted into Surface A's structured records.

For the full ROM reverse-engineering pipeline this annotation step sits
inside — disassembly → annotation → edit → export → assemble → link → pack →
validate — see [`REASSEMBLY_PIPELINE.md`](REASSEMBLY_PIPELINE.md).

---

## The 13-dimension annotation standard

Independent of which surface produces them, prose annotations that are
promoted to durable reference documentation follow the 13-dimension
standard in [`ANNOTATION_TEMPLATE.md`](ANNOTATION_TEMPLATE.md): How, Why,
History, Diagrams, Dependencies, Dependents, Hardware, Memory Model, Error
Paths, Compatibility, External References, Known Issues, and Modern Notes,
each with a machine-readable RAG summary header so `romiigs` retrieval and
reference browsing can parse them reliably. The template mandates ASCII
diagrams (no Mermaid) inside annotation files, valid cross-reference links,
and an explicit "would this pass academic peer review?" bar.

The **cold-read test** is the acceptance criterion for a Pass 2 annotation:
a reader fluent in 65816 + the IIgs platform generally, but unfamiliar with
the specific routine, must be able to predict — from the annotation alone —
its entry/exit register state, what memory it touches, which edge conditions
trigger which return paths, who calls it and why, and (to at least "medium"
confidence) why it was structured that way. If any of those cannot be
predicted, the annotation is incomplete and is revised before the module is
considered Pass-2-complete.

---

## Provenance discipline

Every annotation surface obeys the same rule, which is the reason this work
is owned rather than derived:

1. **Recovered, not copied.** Annotations describe bytes the toolchain
   disassembled. The recovered `.s`, its labels, and its equates are
   heuristic products of Pass 1, not a source lookup.
2. **Reference names are a signal, never an output.** Where a reference
   build exists, its symbol names train the heuristics (via the accuracy
   loop); they are never emitted.
3. **Evidence or a confidence marker.** Pass 2 records anchor each claim to
   a source citation or tag it with an explicit confidence level; nothing is
   asserted without one or the other.
4. **Owned platform references only.** Pass 2's platform context is drawn
   from the re-authored, in-tree toolbox / GS-OS / ROM references, not from
   external verbatim documentation.

---

## Status summary (proven vs planned)

| Component | Path | Status |
|-----------|------|--------|
| CIDAR Pass 1 engine | `apps/deasmiigs/` (51 modules) | Shipping |
| Optional inline LLM enrichment (`--ai-name` / `--ai-describe`, Ollama) | `apps/deasmiigs/src/ai_assist.c` (Sprint 8.1) | Shipping |
| Round-trip validation (disasm → reasm → binary compare) | `deasmiigs` + `asmiigs` | Shipping |
| Accuracy loop (name-inference measurement) | `scripts/differential/cidar_accuracy.py` | Shipping |
| romiigs interactive AI annotation | `apps/romiigs/` + Ollama | Shipping (GUI) |
| Pass 2 record schema (v1.0) | `design/PASS2_ANNOTATION_SCHEMA.md` | Ready |
| Pass 2 LLM population → `docs/annotated/` | (DEBUG_ROADMAP Iteration 9) | Planned |

---

## Related documents

- [`ANNOTATION_TEMPLATE.md`](ANNOTATION_TEMPLATE.md) — the 13-dimension
  annotation standard and quality checklist.
- [`design/PASS2_ANNOTATION_SCHEMA.md`](design/PASS2_ANNOTATION_SCHEMA.md) —
  the canonical per-function Pass 2 record schema (v1.0).
- [`design/CIDAR_TUNING_BACKLOG.md`](design/CIDAR_TUNING_BACKLOG.md) — the
  heuristic-tuning backlog fed by the accuracy loop.
- [`design/DEBUG_ROADMAP.md`](design/DEBUG_ROADMAP.md) — Iteration 9 defines
  the Pass 2 rollout and the `docs/annotated/` storage target.
- [`REASSEMBLY_PIPELINE.md`](REASSEMBLY_PIPELINE.md) — the end-to-end ROM
  reverse-engineering pipeline that this annotation step sits inside.
