# CIDAR — Agent-Native Source-Recovery Methodology (tracked home)

This directory is the **tracked, shippable home** of the CIDAR agent-native methodology: the doctrine, the
ADR, the curation process, and the coverage ledgers.

> **Changed in v3.** In v2 the live `.claude/` copies were git-ignored, so `docs/cidar/` carried duplicate
> tracked copies of `cidar.md` and `cidar-enhance.js`. v3's `.gitignore` re-admits `.claude/commands/` and
> `.claude/workflows/` (`!` negations), so **those two files are tracked in place and are canonical** —
> there is deliberately no second copy here to drift against.

| Artifact | Canonical location | What it is |
|----------|--------------------|------------|
| `/cidar` methodology skill | `.claude/commands/cidar.md` (tracked) | The output-quality-first, `/decide`-grade recovery doctrine: CONFIG + classification + recon→strategize→recover→understand→gate→critic→audit-trail phases, each ending in a self-audit, with the anti-anchoring/anti-hallucination lens and the round-trip + grounded-in-evidence invariants. |
| `cidar-enhance` fan-out workflow | `.claude/workflows/cidar-enhance.js` (tracked) | The scale engine: partition → fan-out enrich (academic bar, shared context) ‖ **DISTILL (parallel)** → reconcile names → round-trip gate → completeness critic. The AI provider IS the Claude sub-agent fleet (no Ollama, no API key, no HTTP). |
| **Owned macro library** (the DISTILL byproduct) | `stdlib/primitives/` (callable) | — (tracked, not `.claude/`) | The second half of the flywheel: `INDEX.md` (catalog/taxonomy/signatures/invariants) + `CURATION.md` (the reasoning-driven ingest) + `CURATION-LOG.md` (the audit trail) + per-domain `*.macros.asm` (owned, re-authored parameterized primitives) + `tests/`. Grown transparently by `/cidar` Phase 4D; seeded from the ABM run. |

## The flywheel (the second deliverable)

**Owner direction, 2026-10-16:** the flywheel also supports agent-reasoned
architectural refinement. Apply the paired
[`shared-foundation contract`](../SHARED_FOUNDATION.md#corpus-informed-architectural-refinement-owner-direction-2026-10-16)
and [`curation promotion rules`](../../stdlib/primitives/CURATION.md#measured-refinement-and-promotion-owner-direction-2026-10-16).
Archive frequency measures prevalence; historical forms can be refined, fused
or superseded with evidence, while useful implementation tradeoffs remain.
The first bound runtime pilot and its remaining scope are recorded in the
existing acceptance queue and
[`block-copy evidence`](../../stdlib/primitives/system/blockmove-evidence-20261016.md).

Recovery is also recognition. The same understanding that academically comments a routine recognizes its
reusable primitives ("this is a block move / a shift-add multiply / an RWTS loader / an LZ unpacker / an
IRQ dispatcher"). That recognition is **free feedstock**. `/cidar` Phase 4D (the fan-out's `Distill`
phase, **parallel** with Enrich) curates those primitives into the **owned macro library** at
`stdlib/primitives/` — so ONE `/cidar` call yields the recovered source **and** an enriched library. At
corpus scale the toolchain is built as a byproduct, and it *accelerates* (a clean canonical entry = instant
recognition + a ready doc next run).

**Curated, not accumulated** (`stdlib/primitives/CURATION.md`): every candidate runs a tiny `/decide` —
RETRIEVE the closest match → REASON the 5-way (UNIQUE / BETTER / MERGEABLE / IMPROVABLE / REDUNDANT) → ACT
(owned-redrawn, never byte-copied) → HOUSEKEEP at every step (taxonomy, consolidate near-dupes, prune,
re-assemble) → RECORD the rationale. Invariants: best-version-wins, no near-duplicates, coherent taxonomy,
provenance+occurrence tracked, owned-redrawn only. **Transparent + additive**: DISTILL reads the
understanding and writes ONLY the library — the recovered `.s` + its byte-identical round-trip are
UNAFFECTED.

## How it runs

The agents ARE the LLM (login-account Max). The deterministic transforms run as **agent-orchestrated
deasmiigs steps** the agent invokes + inspects + composes; the understanding / naming / academic commentary
is the agent + sub-agents natively. Drive it via `/cidar` over a binary or disk image; the methodology
classifies the target, strategizes, recovers (deasmiigs), then enriches (single-agent or the `cidar-enhance`
fan-out), gates byte-identical, critiques completeness, and ships the enhanced `.s` + `AUDIT.md`.

## The deasmiigs enabler

The agent-native flow needs the **structured/intermediate emit** that lets the fleet consume the engine's
analysis. It is **already present and golden-neutral**: `deasmiigs --export-analysis <FILE>` emits the
complete analysis JSON (`functions`, `call_graph`, `equates`, `strings`, `jump_tables`, `data_structures`,
`variables`, `hardware`, `memory_map` for code-vs-data, `cross_references`). No deasmiigs source change was
required — verified by running it. If a future target needs a field it lacks, add it additively + golden-
neutrally (confirm the golden + full ctest) per the methodology's Golden-neutral rule.

## Smoke-test plan

1. `deasmiigs <file> --cpu <CPU> --format <fmt> --load <ADDR> --entry <ADDR> <equates> --equates --clean
   --trace --quality-report --export-analysis work/analysis.json -o work/<t>.s` — confirm quality-report is
   sane for the class + the bare `.s` round-trips (`--validate-exact`).
2. `cidar-enhance { source: work/<t>.s, binary: <file>, analysis: work/analysis.json, cpu, load, format,
   toolboxDocDir: docs/api, out: work/<t>.enhanced.s }` — fan-out enrich + reconcile + gate + critic.
3. Confirm `enhanced.s` reassembles **byte-identical** (the gate); review the critic's coverage table; write
   `AUDIT.md`. A good reference target: ABM (Muse 1980, 6502, load `$0800`) from the README archaeology table.
