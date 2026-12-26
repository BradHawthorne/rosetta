# Pass 2 Annotation Schema

**Schema version:** 1.0 (annotation-record schema; independent of the
Rosetta product version, currently 3.0.0)
**Status:** Specification for the canonical annotation format produced by
a max-reasoning LLM (Pass 2) in the two-pass annotation architecture:
mechanical CIDAR Pass 1 (`deasmiigs`, shipping) + LLM Pass 2 (this format
— schema ready, `docs/annotated/` not yet populated; planned in
`DEBUG_ROADMAP.md` Iteration 9). `docs/annotated/` here is the planned
owned CIDAR Pass-2 output tree, distinct from any excluded Apple source.

> **CIDAR = `deasmiigs`**, the source-recovery engine in the Rosetta
> toolset. Pass 1 is deterministic and heuristic (no LLM); Pass 2 is the
> LLM refinement layer whose output this document specifies.

---

## Purpose

Pass 2 output is the intended **canonical form** of the recovered,
annotated source — the form downstream consumers read once it is
populated: humans, future LLM sessions, CIDAR's tuning corpus, and
tooling that cross-references modules.

The schema exists to:

1. **Validate comprehension** — the schema forces every claim about
   code to carry evidence (citations, confidence) or be explicitly
   marked as speculation
2. **Enable cross-referencing** — structured fields let tools link
   "this function calls X in module Y" without prose parsing
3. **Support CIDAR tuning** — per-function annotations become the
   supervised corpus for CIDAR's heuristic tuning (the accuracy loop
   in `scripts/differential/cidar_accuracy.py`)
4. **Make the cold-read test tractable** — a consistent shape means
   readers know where to find what they need

---

## Pipeline context

Pass 2 is one stage in the recovery pipeline. Pass 1 (`deasmiigs`) is
fully mechanical; Pass 2 refines its output into this schema; an
accuracy loop feeds tuning findings back into Pass 1's heuristics.

```
  input OMF ─▶  deasmiigs (CIDAR)  ─────▶  Pass 1 artifacts
   (.omf)        Pass 1: mechanical         ├─ recovered .s     (heuristic-annotated)
                 disassembly +              └─ .dproj sidecar   (symbols, call_graph,
                 heuristic name-inference                        data_edges — CIDAR-TUNE-006)
                                                     │
                                                     │  (measurement, when a reference
                                                     │   build is available)
                                          scripts/differential/cidar_accuracy.py
                                          name accuracy vs reference names
                                          = TRAINING SIGNAL only, never copied into output
                                                     │
                                                     ▼
                 max-reasoning LLM  ───────▶  <module>.pass2.json   (THIS schema)
                 Pass 2: reads .s + .dproj         │
                 + owned platform refs             ▼
                          consumers: humans · romiigs RAG · downstream tooling · CIDAR tuning corpus
```

The accuracy loop is a discipline, not a shortcut: CIDAR's Pass 1 output
is always heuristic-derived, **never a source lookup**. Where a reference
build exists, its symbol names are a supervised training signal that
`cidar_accuracy.py` scores; they do not appear verbatim in output.

---

## Annotation unit: per-function

Pass 2 emits one annotation record per function (labeled subroutine,
interrupt handler, entry point, etc.). Whole-file notes live at the
file level; per-block notes live inside function records.

---

## Schema

The worked example below is `testrom`, the GSSquared author's hand-written
Apple IIgs softswitch-test ROM (a tracked, opt-in fixture; the fixture
itself is not distributed with the public tree). It is the smallest
complete same-author source+binary round-trip fixture available and the
module that surfaced the `CIDAR-TUNE-001..007` heuristics (see
`CIDAR_TUNING_BACKLOG.md`), which is why it serves as the worked example
here. Its shipped-vs-rebuilt comparison is tracked as a differential
**ratchet** scenario (`m1a_testrom_shipped_vs_rebuilt`), **not** a
byte-identical proof: it currently differs by a small residual (~362
bytes, within a 400-byte budget) traced to a documented source/binary
revision divergence in the fixture itself — the tracked `.asm` uses
`lda $E0C000` where the shipped binary used `lda $C000` — which is not
recoverable on the Rosetta side. Paths are illustrative.

```json
{
  "schema_version": "1.0",
  "module": {
    "name": "testrom",
    "source_files": [
      "build/recovered/testrom/testrom.s"
    ],
    "reference_omf_path": "fixtures/testrom/testrom.omf",
    "rebuild_omf_path": "build/recovered/testrom/testrom.omf",
    "pass1_disasm_path": "build/recovered/testrom/testrom.s",
    "pass1_project_path": "build/recovered/testrom/testrom.dproj",
    "pass2_author": "max-reasoning LLM (model + revision)",
    "pass2_date": "2026-07-13",
    "annotation_accuracy_ground_truth_delta": null
  },
  "functions": [
    {
      "name": "wait_key",
      "address_shipped": "$F805",
      "address_rebuilt": "$F805",
      "source_citation": {
        "file": "build/recovered/testrom/testrom.s",
        "line_start": 412,
        "line_end": 471
      },
      "purpose": "Block until a key is available, read its code, and clear the keyboard strobe before returning to the caller.",
      "algorithm": "Polls the keyboard data register KBD ($C000) in a tight loop, testing bit 7 (key-ready). When a key is present, loads the 7-bit key code, then writes any value to KBDSTRB ($C010) to acknowledge and clear the strobe so the next key can be detected. No timeout: the loop runs until a key arrives.",
      "why_this_way": "The Apple II/IIgs keyboard latches one keypress in KBD with bit 7 as the ready flag; the strobe must be cleared explicitly or the same key reads forever. A blocking poll is the smallest correct primitive for a diagnostic ROM that has nothing else to do while waiting for input.",
      "inputs": {
        "flags": "8-bit accumulator sufficient (M=1); no register parameters on entry"
      },
      "outputs": {
        "A": "7-bit key code (bit 7 clear) on return",
        "C": "carry undefined; caller reads A directly"
      },
      "preconditions": [
        "keyboard soft switches at power-on defaults",
        "bank $00 addressable for direct $C0xx I/O"
      ],
      "postconditions": [
        "KBDSTRB has been cleared (next keypress is detectable)",
        "X and Y preserved across the call"
      ],
      "side_effects": [
        "Writes KBDSTRB ($C010) to clear the strobe",
        "Busy-waits indefinitely on the key-ready poll (no timeout)"
      ],
      "failure_modes": [
        {
          "condition": "No key is ever pressed",
          "behavior": "the routine blocks forever (by design; there is no timeout path)",
          "caller_expectation": "call only when a blocking wait for input is intended"
        }
      ],
      "invariants": [
        "The keyboard strobe is always cleared before return (no stuck-key leak to the next caller)",
        "Re-entrant safe: uses no writable static state, only the hardware registers"
      ],
      "alternatives_considered": [
        {
          "approach": "Interrupt-driven ADB key read",
          "why_not": "testrom predates any toolbox/ADB init in its own boot path; a direct $C000/$C010 poll needs no setup and no interrupt vectors."
        }
      ],
      "cross_references": [
        {
          "kind": "called_by",
          "target": "main_loop",
          "module": "testrom",
          "address": "$F94C"
        },
        {
          "kind": "reads",
          "target": "KBD",
          "module": "hardware",
          "address": "$C000"
        },
        {
          "kind": "writes",
          "target": "KBDSTRB",
          "module": "hardware",
          "address": "$C010"
        }
      ],
      "historical_context": "This poll-and-clear pattern is the same contract as the Apple II monitor's RDKEY/KEYIN, which has read KBD at $C000 and cleared the strobe at $C010 since 1977; IIgs diagnostic code inherits the convention unchanged.",
      "modernization_notes": "Candidate for a timeout parameter so the routine can be reused in a non-blocking context. The magic addresses $C000/$C010 read better as named KBD/KBDSTRB equates — CIDAR already performs this substitution (see CIDAR-TUNE-005 semantic-equate credit).",
      "confidence": {
        "purpose": "high",
        "algorithm": "high",
        "why_this_way": "medium",
        "name": "medium",
        "historical_context": "medium"
      }
    }
  ],
  "module_level_notes": {
    "entry_point_map": {
      "$F800": "cold_start",
      "$FFFC": "reset_vector -> cold_start"
    },
    "shared_state": [
      "PAGEPTR long pointer at DP $06-$08 (recognized as a 24-bit zp_lptr triple, CIDAR-TUNE-001)",
      "Bank $00 hardware-register access ($C0xx) via absolute addressing"
    ],
    "invariants_assumed_platform_wide": [
      "8-bit diagnostic ROM: enters in emulation/8-bit mode; direct $C0xx I/O in bank $00"
    ],
    "file_organization": "testrom is recovered as a single module; multi-file modules list each contributing source in module.source_files in inclusion order."
  }
}
```

---

## Field semantics

### `schema_version`

Semver for **this annotation schema** (not the Rosetta product version).
Breaking changes to field meaning require a major bump; additive fields
are minor bumps.

### `module.*`

Metadata tying the annotation to the concrete artifacts:

- `name` — human-readable module identifier
- `source_files` — all files that contribute to the rebuilt OMF, in
  inclusion order where relevant. For a module recovered from binary,
  this is the CIDAR-emitted `.s`; for a multi-file module, each source.
- `reference_omf_path` — path to the original/reference OMF being
  recovered (the byte-diff baseline for round-trip fidelity). May be
  `null` when only recovered source exists.
- `rebuild_omf_path` — path to Rosetta's re-built output for the same
  module (what `deasmiigs --compare` / the differential harness diffs
  against `reference_omf_path`)
- `pass1_disasm_path` — CIDAR Pass 1 recovered assembly (`.s`), the
  primary human-readable Pass 2 input
- `pass1_project_path` — CIDAR Pass 1 `.dproj` sidecar: structured
  symbols plus the `call_graph` / `data_edges` arrays (CIDAR-TUNE-006),
  so Pass 2 and downstream tooling read the graph without re-parsing `.s`
- `pass2_author` — the model + revision that produced the annotation
  (so future iterations can identify generational drift). Vendor-neutral
  by convention; record the concrete model used per run.
- `pass2_date` — ISO 8601 date
- `annotation_accuracy_ground_truth_delta` — optional number tracking
  per-module CIDAR name accuracy (see `scripts/differential/cidar_accuracy.py`).
  Populated only when a reference build is available; the reference
  names are a **training signal**, never copied into the annotation.

### `functions[].*`

The bulk of the annotation. Required fields:

| Field | Requirement | Purpose |
|---|---|---|
| `name` | required | Matches CIDAR label / recovered symbol |
| `address_shipped` | required if known | Address in the reference (original) OMF |
| `address_rebuilt` | required | Where Rosetta places it (usually identical) |
| `source_citation` | required | file + line range in the recovered `.s` — the anchor for every other claim |
| `purpose` | required | One-sentence "what does this function achieve?" |
| `algorithm` | required | Prose description of HOW, not what |
| `why_this_way` | required | Design rationale; may be speculative (marked low-confidence) |
| `inputs` / `outputs` | required | Register-level ABI contract |
| `preconditions` / `postconditions` | required | Invariants at the boundaries |
| `side_effects` | required | Memory touches, timing envelope, register clobber beyond normal |
| `failure_modes` | required | Enumerated error/edge paths with caller expectations |
| `invariants` | required | What must remain true across the call |
| `alternatives_considered` | optional | Engineering tradeoffs the author evaluated (may be zero — not every function has alternatives worth discussing) |
| `cross_references` | required | Calls out, called-by, related routines |
| `historical_context` | optional | Connections to earlier Apple code, technotes, industry patterns |
| `modernization_notes` | optional | Where defensible modernization applies |
| `confidence` | required | Per-field confidence — `high` / `medium` / `low` / `speculation` |

### `confidence` values

- **high**: directly cited in the recovered source, comments, or a
  documented platform reference; or derivable with certainty from the
  code itself
- **medium**: strong inference from code + context; reasonable alternative
  interpretations exist but are less well-supported (typical for a CIDAR
  auto-inferred name, e.g. `wait_key` from a keyboard-poll idiom)
- **low**: plausible reading; speculative; reader should verify before
  relying on it for downstream work
- **speculation**: explicit guess made to fill a gap; always mark rather
  than hide

Per-field confidence keys mirror the annotation fields (`purpose`,
`algorithm`, `why_this_way`, `name`, `historical_context`, …); include a
key for any field whose confidence is below `high`.

### `cross_references[].kind`

One of:

- `calls` — this function transfers control to target
- `called_by` — target transfers control here
- `reads` — this function reads memory/state owned by target
- `writes` — this function mutates memory/state owned by target
- `handshakes` — bidirectional protocol (ADB, RTC, serial, etc.)
- `supersedes` — this function replaces a legacy implementation (rare;
  implies a naming/behavioral contract change)

For hardware registers, use `module: "hardware"` with the `$C0xx` (or
other soft-switch) address, as in the `wait_key` example above.

---

## Storage format

`docs/annotated/` is the **planned** Pass 2 output tree — **not yet
populated** in the public tree; the schema is ready and Pass 2 population
is planned (DEBUG_ROADMAP Iteration 9). It fills incrementally as modules
are recovered and annotated. When populated:

- File per module: `docs/annotated/<module-path>/<module>.pass2.json`
- Example: `docs/annotated/testrom/testrom.pass2.json`
- JSON Lines (`.jsonl`) alternative when a module has many functions
  and single-file JSON gets unwieldy; one JSON object per line, module
  metadata in the first line

---

## Generation workflow

1. CIDAR runs Pass 1 → produces the recovered `.s` and the `.dproj`
   project sidecar (disassembled + heuristic-annotated + call/data graph)
2. When a reference build is available, `cidar_accuracy.py` scores Pass 1
   symbol names against the reference names → per-module accuracy number
   (a **training signal** that drives heuristic tuning, not output)
3. The max-reasoning LLM (Pass 2) reads:
   - the Pass 1 recovered `.s`
   - the Pass 1 `.dproj` structured facts (symbols, call graph, data edges)
   - the owned in-tree platform references for the subsystem — the
     re-authored toolbox / GS-OS references under `docs/api/toolbox/`
     and `docs/api/gsos/`, and the ROM references under `docs/rom/`
4. The LLM emits Pass 2 annotations in this schema → `<module>.pass2.json`
5. Annotations are schema-validated and commit-reviewed. The "cold-read
   test" is applied: can someone unfamiliar with the code predict its
   behavior from the annotations alone? If not, revise.

---

## Cold-read test criteria

An annotation passes the cold-read test when a reader familiar with
65816 + Apple IIgs platform generally but not this specific code can,
using only the annotation, predict:

- Register state at function entry/exit
- What memory the function will touch
- What error/edge conditions trigger which return paths
- Which other functions call this one (and why)
- Why the code was structured this way, to at least "medium" confidence

If any of those predictions can't be made from the annotation, the
annotation is insufficient for that function and should be refined
before the module is considered Pass-2-complete.

---

## References

- [`../ANNOTATION_TEMPLATE.md`](../ANNOTATION_TEMPLATE.md) — the 13-dimension
  annotation standard (annotation standards generally)
- [`CIDAR_TUNING_BACKLOG.md`](CIDAR_TUNING_BACKLOG.md) — the heuristic-tuning
  backlog fed by the accuracy loop (source of the `testrom` findings above)
- [`DEBUG_ROADMAP.md`](DEBUG_ROADMAP.md) — Iteration 9 defines the Pass 2
  annotation-pipeline rollout and the `docs/annotated/` storage target
- `scripts/differential/cidar_accuracy.py` — the accuracy-measurement tool
  that `module.annotation_accuracy_ground_truth_delta` references
