# CIDAR Tuning Backlog

**Living document** — grows as per-module validation work surfaces
specific heuristic improvements. Each entry is a concrete tunable
in CIDAR's name-inference / annotation pipeline, with the finding
that motivated it.

This backlog is the feedback signal from ground-truth-supervised
measurement. Items get implemented in CIDAR (`deasmiigs`, the
source-recovery engine) as bandwidth permits; each implementation
should improve accuracy on the module that surfaced it *and*
generalize across modules.

**Cardinal discipline (methodology leg 4).** CIDAR's output is *always*
heuristic-derived — never a source lookup. Ground-truth source names are
the **training signal** used only to *score* the heuristics; they are
never copied into the recovered listing. "Accuracy" here means
`matches-to-ground-truth / total-named-symbols`, and it is expected to
trend up per module as the tunables below land.

```
   input binary
        │  Pass 1  (heuristic disassembly — NEVER a source lookup)
        ▼
 ┌────────────────────┐   auto-assigned names
 │  deasmiigs (CIDAR) │   loc_… / data_… / zp_lptr_… / *_Handler / …
 └────────────────────┘
        │
        ▼
 ┌────────────────────────┐   matches / misses / extras
 │ cidar_accuracy.py      │   (+ semantic-equate credit)   ◄── ground-truth
 │ (differential harness) │                                    source names
 └────────────────────────┘        (TRAINING SIGNAL, not output)
        │  misses that look pattern-generalizable (not one-offs)
        ▼
 ┌────────────────────┐   land heuristic ─► re-measure EVERY prior module (Δ)
 │  this backlog      │   ◄── regression gate: no module's Δ may go negative
 │  (CIDAR-TUNE-NNN)  │
 └────────────────────┘
```

See also:
- `scripts/differential/cidar_accuracy.py` — measures the per-module
  accuracy delta (matches / misses / extras, with semantic-equate credit)
  inside the differential harness (`scripts/differential/`)
- `docs/design/PASS2_ANNOTATION_SCHEMA.md` — defines the Pass 2
  annotation output format (the planned `docs/annotated/<module>/`
  tree, not yet populated; DEBUG_ROADMAP Iteration 9).
  Note: `docs/annotated/` is the **planned owned CIDAR Pass-2 output**
  tree — heuristic-recovered annotations authored by this pipeline,
  not excluded or imported Apple source.
- `docs/design/DEBUG_ROADMAP.md` — the wider deasmiigs / source-recovery roadmap
- `apps/deasmiigs/src/` — the CIDAR engine these tunables land in
  (`disasm.c`, `name_inference.c`, `project.c`)

---

## Measurement protocol

For each CIDAR improvement landed:

1. Re-run accuracy measurement on every module already processed
2. Record delta (positive = improvement; negative = regression in
   another module)
3. Record the measured delta where deltas currently live — inline in
   this backlog's "Implemented" section. (The per-module Pass 2
   annotation tree `docs/annotated/`, defined by
   `docs/design/PASS2_ANNOTATION_SCHEMA.md` and scheduled in
   DEBUG_ROADMAP Iteration 9, is not yet populated.)
4. Move the backlog entry to "✓ Implemented" with date + delta

Expected trajectory: accuracy trends up per module. There is no
automatic learning step — each tunable below hand-encodes a platform
naming convention as a heuristic, informed by the measured misses, so
later modules start from a stronger baseline as the rule set accumulates.

---

## Backlog items

### Category: Name-inference heuristics

#### CIDAR-TUNE-001 — Variable-scope locals vs. globals

**Surfaced by:** testrom M1a (2026-04-23)

**Status:** ✓ **Partial 2026-04-23** — 24-bit long-pointer triples
now recognized.  Two-byte pointer pairs and generic variables were
already named.
- `apps/deasmiigs/src/disasm.c`: new `long_indirect_count` tracks
  `[dp]` / `[dp],Y` addressing uses (opcodes A7/B7/07/17/etc.).
  When at least one occurs, the DP triple dp/dp+1/dp+2 is labeled
  `zp_lptr_XX` / `zp_lptr_XX_hi` / `zp_lptr_XX_bank` instead of
  two separate names plus a generic var.

**Measurement delta:** testrom's PAGEPTR (DP $06-$08) was named
`zp_ptr_06` / `zp_ptr_06_hi` / `zp_var_08` (the bank byte looked
generic).  Now `zp_lptr_06` / `zp_lptr_06_hi` / `zp_lptr_06_bank` —
the bank byte is correctly grouped with the pointer.

**Residual (not yet implemented):**
- Semantic-name inference for commonly-used DP roles (cursor row /
  column, line-base pointer, table index).  Would need consistent-
  usage-pattern matching: e.g., the DP variable used as the `Y`
  register in `sta (lnbase),Y` is likely a column offset.  Out of
  scope for this quick fix.

---

#### CIDAR-TUNE-002 — Print-routine pattern recognition

**Surfaced by:** testrom M1a (2026-04-23)

**Finding:** testrom has `PRCHR`, `PRHEX`, `PRNTLP`, `PRNTPAGE`,
`PRNTPAGE2`, `CLRSCRN`, `CLRSCRN2`, `SETLN`. These are classic
Apple II / IIgs print-and-clear routines. CIDAR has no heuristic
for detecting them.

**Heuristic gap:** Print routines usually follow a shape:
- Loop over character/byte sequence
- Output via `JSR` to a character-output routine
- Return when counter hits limit or NUL byte found

Clear-screen routines follow:
- Loop writing fixed value to display memory ($0400-$07FF, $2000-$3FFF)
- Return

**Proposed tuning:** Add pattern-matchers for these idioms. Name
detected routines with prefix like `Print_`, `Clear_`, `Draw_`.
Even if the specific role isn't identifiable, group membership
("I/O output routine" vs "general routine") is useful signal.

---

#### CIDAR-TUNE-003 — Line-table detection (SETLN pattern)

**Surfaced by:** testrom M1a (2026-04-23)

**Status:** ✓ **Implemented 2026-04-23**.
- `apps/deasmiigs/src/disasm.c` — new detector scans for runs of ≥8
  consecutive 2-byte little-endian values that all fall within one
  of the canonical display-memory ranges (text page 1 $0400-$07FF,
  text page 2 $0800-$0BFF, hires page 1 $2000-$3FFF, hires page 2
  $4000-$5FFF, GS SHR $2000-$9FFF).  The first entry's low byte
  must match a valid table-origin offset ($00/$28/$50 for text
  rows, $00/$80 for hires and $00/$80/$A0 for SHR scanlines) to rule
  out coincidental byte sequences.
- When a table is detected, symbols named `data_XXXXXX`,
  `loc_XXXXXX`, or `L_XXXXXX` at the table's start address are
  renamed to `TextLineTable_Page1` / `HiresLineTable_Page1` /
  etc.  Collisions append a `_XXXXXX` address suffix.

**Measurement delta:** testrom's `LNTBL` at $F98A now auto-names
as `TextLineTable_Page1` (was `data_00F98A`).  First false-positive
candidate (SWITCHTBL byte sequence at $F8EF whose pairs fell
numerically in $2000-$3FFF) is rejected by the origin-byte guard.

**Residual:**
- Could add 3-byte-address SHR tables at $E12000+ (currently matched
  via low-16-bit range only).
- Could handle DCB-padded tables where leading entries are zero.

---

#### CIDAR-TUNE-004 — Interrupt-handler vs. regular routine

**Surfaced by:** testrom M1a (2026-04-23)

**Status:** ✓ **Implemented 2026-04-23**.
- `apps/deasmiigs/src/disasm.c` — new vector-table discovery step
  inside `disasm_analyze`.  Scans the native ($FFE4/$FFE6/$FFE8/
  $FFEA/$FFEE) and emulation ($FFFA/$FFFC/$FFFE) vector addresses
  if the binary covers them, reads the 2-byte targets, and seeds
  each as a code entry point via `add_target` + `trace_code_flow`.
  Handles binaries at any bank (aligns vector address to
  `base_address`'s high bits).
- `apps/deasmiigs/src/name_inference.c` — new `name_from_vector_table`
  rule emits 85%-confidence names (`IRQ_Handler`, `NMI_Handler`,
  `Reset_Handler`, `COP_Handler`, `BRK_Handler`, `ABORT_Handler`)
  when a function's 16-bit address is stored at a vector location.
  Sparse-code guard bypassed for `irq_`-prefixed auto-labels so
  SEI/BRA-self stubs aren't falsely dismissed.

**Measurement delta:** testrom — `IRQHNDL` at $F9CA was previously
emitted as inline `DB $78,$80,$FD,...` data (0/1 xrefs, never
identified as code).  Now correctly promoted to a named
`IRQ_Handler` function:
```
IRQ_Handler sei
            bra  IRQ_Handler
```
The ground-truth `IRQHNDL` remains a "miss" under exact-name
scoring, but the function is now structurally present —
appropriate for annotation-maturity reporting and
future handler-name semantic-match crediting.

**Residual:**
- `cidar_accuracy.py` could credit `*_Handler` ↔ `*HNDL` /
  `INT*HANDLER` / `IRQ*` as a name-shape semantic match.
- Vector-table DISCOVERY of non-standard locations (e.g., PIC-like
  chained vectors, GS/OS interrupt mgr at fixed DP offsets) — out
  of scope for this change.

---

### Category: Semantic-improvement detection

#### CIDAR-TUNE-005 — Semantic equate substitution credit

**Surfaced by:** testrom M1a (2026-04-23)

**Finding:** CIDAR correctly substitutes hardware equates (`TXTSET`
for `$C051`) but the accuracy metric counted these as "misses"
(ground-truth name wasn't found) AND "extras" (CIDAR name not in
source) — double-penalizing a defensible improvement.

**Status:** ✓ **Partially resolved 2026-04-23** via
`scripts/differential/cidar_accuracy.py` update. Hardware-equate
substitution now credits as semantic match. testrom accuracy
improved 0% → 37.5% with this change alone.

**Residual work:**
- ✓ **Landed** — equate map extended beyond hardware to ROM entry
  points (`$FDAD` → `COUT`, `$FF69` → `MONZ`, `$FCA8` → `WAIT`,
  etc.) via the `apple2rom.equ` / `prodos.equ` maps; see the
  Implemented list below.
- Still open — handle Pascal / GS/OS tool numbers similarly
- Still open — credit structural-name substitutions (e.g., CIDAR emits
  `ProDOS_Open` where source uses raw `$BF00` call)

---

### Category: Cross-reference building

#### CIDAR-TUNE-006 — Call-graph completeness

**Surfaced by:** testrom M1a (2026-04-23)

**Status:** ✓ **Implemented 2026-04-23** — call-graph AND data-
access edges now emitted in `.dproj`.
- Added `project_call_edge_t` + `project_data_edge_t` structs and
  corresponding array fields to `project_t`.
- New `project_set_call_graph()` / `project_set_data_edges()` API
  in `project.c` that replaces the project's snapshot.
- `project_save()` emits optional trailing `"call_graph"` and
  `"data_edges"` arrays with `{"from", "to", "kind"}` entries.
  `kind` is `jsr`/`jsl` for calls, `read`/`write` for data.
- `disasm.c`'s project-save path materializes call edges from
  `ctx->call_edges[]`, and data edges from
  `ctx->disasm_xref_ctx->refs[]` filtered to targets that have a
  symbol (auto-label or user annotation) so the list stays focused
  on meaningful accesses instead of every LDA/STA.
- Verbose output reports `N call edges, M data edges`.

**Measurement delta on testrom:** 23 call edges + 6 data edges
exported.  Pass 2 consumers (annotation authors, documentation
generators, downstream tooling) can now read a structured call +
data graph without re-parsing the `.s` source.

---

#### CIDAR-TUNE-007 — Function boundary bisection bug

**Surfaced by:** testrom M1a (2026-04-23)

**Status:** ✓ **Implemented 2026-04-23**.
- `apps/deasmiigs/src/name_inference.c` — new
  `loc_label_is_intra_function` helper inspects the xrefs for a
  `loc_XXXXXX` label.  If it has at least one BRANCH/JUMP xref and
  ZERO CALL xrefs, it's treated as an intra-function landing pad
  (loop head, conditional target) rather than a separate function
  boundary.  `find_func_end` now skips such labels when computing
  the function extent.
- Kept conservative: labels with no incoming xrefs remain
  boundaries (unreachable code / data-with-label stays separate).

**Measurement delta on testrom:**
- Before: `get_value` ($F903-$F907, 2 instrs, txt=0, named "tiny
  load-only leaf") — CLRSCRN's 2-instr prologue dismissed.
- After: `write_text_screen` ($F903-$F920, 13 instrs, txt=1, named
  "writes text screen memory") — full CLRSCRN body recognized.
- Also fixed the KFF function boundary: expanded from $F805-$F830
  (19 instrs) to $F805-$F89D (65 instrs), which correctly includes
  the keyboard-read loop.  CIDAR now names it `wait_key`
  (keyboard read + strobe, 80% confidence) instead of `check_key`.
- PRNTPAGE-like function at $F94C extended to $F97C (21 instrs,
  loop=1) and auto-named `main_loop_2`.

**Regression evidence:** the full CTest suite was green at landing and
remains green under the current serial gate (201/201); differential
scenario `m1a_testrom_shipped_vs_rebuilt` still within budget.

**Residual:** The name-match accuracy score is unchanged because
`write_text_screen` / `wait_key` / `IRQ_Handler` / `main_loop` are
semantic improvements but don't match source labels
(CLRSCRN / KFF / IRQHNDL / loop) character-for-character.  A
semantic-name-match equivalence table could
credit these as matches.

---

### Implemented

- **CIDAR-TUNE-003** (2026-04-23) — Screen-memory line-table
  detection.  testrom's `LNTBL` now auto-names as
  `TextLineTable_Page1`.  See entry above for details.
- **CIDAR-TUNE-004** (2026-04-23) — Interrupt-handler detection via
  CPU vector-table discovery.  testrom's `IRQHNDL` now auto-names
  as `IRQ_Handler`.  See entry above for details.
- **CIDAR-TUNE-005 partial** (2026-04-23) — Extended
  `cidar_accuracy.py`'s semantic-equate map from IIgs-hardware-only
  to a combined map including Apple II ROM entry points
  (`stdlib/include/apple2rom.equ`, 149 entries) and ProDOS MLI calls
  (`stdlib/include/prodos.equ`, 47 entries).  Any CIDAR substitution
  like `JSR COUT` for a source `JSR $FDAD` now credits as a semantic
  match.  testrom's accuracy
  unchanged (testrom doesn't reference ROM entries), but the
  measurement harness is now ready for modules that do.
- **CIDAR-TUNE-001 partial** (2026-04-23) — 24-bit long-pointer
  triple detection.  DP locations used via `[dp]` / `[dp],Y`
  addressing now get `zp_lptr_XX` / `_hi` / `_bank` names for the
  three-byte pointer instead of treating the bank byte as a generic
  variable.  testrom's PAGEPTR ($06-$08) now correctly named.
  Semantic-name inference for H/V/cursor-style DP vars remains on
  the residual list.
- **CIDAR-TUNE-006** (2026-04-23) — Call-graph AND data-access
  edges now exported in `.dproj` sidecars under `"call_graph"` /
  `"data_edges"` arrays.  Each entry is `{"from", "to", "kind"}`.
  Data edges are filtered to targets with symbols so the list is
  focused on meaningful accesses.  testrom exports 23 call edges +
  6 data edges.
- **CIDAR-TUNE-007** (2026-04-23) — Function boundary bisection
  fix.  `loc_XXXXXX` labels reached only by branches/jumps (never by
  CALL) are now treated as intra-function landing pads, so the
  enclosing function boundary extends past them.  CLRSCRN now
  correctly presents as `write_text_screen` instead of the truncated
  `get_value`.

---

## How to add to this backlog

When investigating a module surfaces a CIDAR miss that seems
pattern-generalizable (not a one-off):

1. Copy the template below
2. Assign the next `CIDAR-TUNE-NNN` id
3. Fill in "Surfaced by" (module + date), "Finding" (what CIDAR
   did vs. what ground truth expected), "Heuristic gap" (why the
   current heuristics can't bridge it), "Proposed tuning" (what
   algorithm change would help)
4. Commit under the appropriate category
5. When implementation lands, move to "Implemented" with the
   measured delta

### Template

```markdown
#### CIDAR-TUNE-NNN — <one-line name>

**Surfaced by:** <module> <date>

**Finding:** <what CIDAR emitted vs. ground-truth>

**Heuristic gap:** <why current CIDAR can't do this>

**Proposed tuning:** <specific algorithm change>

**Measurement expected:** <what accuracy change this should produce>
```
