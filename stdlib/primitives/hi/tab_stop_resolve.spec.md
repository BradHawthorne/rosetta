# prim.hi.tab_stop_resolve — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.tab_stop_resolve`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 GSTextEdit, measure.aii). No Apple code copied.
> ROLE: The single shared "advance the pen across one TAB" kernel of GSTextEdit. Given the current horizontal pen position it returns the new pen X after a TAB, choosing one of three tab regimes read live from the active ruler's `tabType`: **noTabs** (advance by one space glyph's width), **equalTabs** (snap to the next fixed-pitch grid stop strictly to the right), or **variableTabs** (advance to the next explicit ascending stop from the ruler's tab list, falling back to a space when the list is exhausted). It is `Export`ed and consumed by every text-layout pass — offset→point measurement, point→offset hit-testing, full/center/right justification width computation, and drawing/word-wrap — so all of GSTextEdit resolves TABs through ONE policy, and the four passes can never disagree about where a tab lands.

## ALGORITHM
Entry: A (16-bit, full native) mirrors `TextHPos` = the pen's current X. `MoveOverTab` brackets the whole body with `phx`/`plx` (X is preserved), calls `GetTabType` to read `TERuler.tabType` from the active ruler, then three-way branches:
- **noTabs (0)** → `useSpace`: index the current style's width table by the space character `' '` (`[WidthTablePtr],y`), mask to a byte (`and #$00FF`), and add to `TextHPos`. Result = `TextHPos + spaceWidth`.
- **equalTabs (1)** → `doEvenTabs`: `GetTabNumber` reads `TERuler.numberOfTabs` — here REPURPOSED as the fixed pixel pitch — into `TempWord`. Accumulate from `#0`: repeatedly `adc TempWord` then `cmp TextHPos`, looping while the running sum `< TextHPos` (`bcc @loop`, the fast path that leaves carry already clear) OR `== TextHPos` (`beq @clear`, the slow path that re-issues `clc` — the source's "extra 2 cycles"). Fall through at the FIRST sum strictly greater than `TextHPos`. Result = least multiple of the pitch (measured from 0, the pen origin) that is strictly `> TextHPos`; a stop landing exactly on the current position is skipped to the next.
- **else = variableTabs (2)** → `doTabList`: `GetTabPtr` returns a pointer positioned AT the `numberOfTabs` word; `ldy #2` skips that word to reach the first tab record. `@loop` reads the leading word of each 4-byte record (`lda [TempPtr],y`), advances Y by 4 (`iny`×4), and loops while the stop `<= TextHPos` (signed compare: `bmi @loop` for stop `< TextHPos`, `beq @loop` for `==`). The first record whose leading word is strictly `> TextHPos` wins; if that word is the `$FFFF` end-of-list sentinel (`cmp #$FFFF / bne foundNewPos`) the code falls through into `useSpace` instead. Result = that tab stop's X (or the space-width fallback).

Common exit `foundNewPos`: `plx` (restore X), `rts` with A = the new pen X. Every caller does `sta TextHPos`.

## DATA MODEL
- `TextHPos` (word): the pen's current X in the measurement pass's left-origin coordinates; the sole in/out value, carried in A.
- Active ruler = `TERuler` (fetched via `SetupRulerPtr` from `TERecord.RulerList`). Fields used: `tabType` (word: `noTabs`/`equalTabs`/`variableTabs`) and `numberOfTabs` (word). `numberOfTabs` is OVERLOADED — for `equalTabs` it is the fixed pixel pitch (`DefaultTabValue` = 64); for `variableTabs` it is the tab count and also the anchor immediately preceding the tab-record array.
- Tab list (variableTabs): the `numberOfTabs` word followed by an array of 4-byte (two-word) per-tab records (declared but commented-out `tabKind`/`tabData` word pair in `TERuler`). `MoveOverTab` reads the LEADING word of each record as the ascending tab-stop X and steps 4 bytes per record; a leading word of `$FFFF` terminates the list. The second word of each record is not examined by this routine.
- `WidthTable` (`RECORD -4`: `charWidth ds.b 256` at offset 0): `[WidthTablePtr],' '` = the byte pixel width of the space glyph in the current style.
- Equates (GlobalEquates): `noTabs`=0, `equalTabs`=1, `variableTabs`=2, `TAB`=9; `DefaultTabType`=`equalTabs`, `DefaultTabValue`=64.

## INVARIANTS
- THREE TAB REGIMES FROM ONE FIELD: `tabType` selects space-advance / fixed-grid-snap / explicit-list, and every text pass (measure, hit-test, justify, draw, wrap) routes its TABs through this one exported routine — so tab semantics can never diverge between passes. [channel: input(tabType) -> output(pen advance)]
- STRICTLY-PAST SEMANTICS: both grid and list modes advance to the first stop STRICTLY greater than `TextHPos` (equalTabs skips a stop exactly on `TextHPos` via `beq @clear` re-add; the list loops while stop `<= TextHPos` via `bmi`+`beq`), so a TAB never leaves the pen where it started. [channel: internal]
- ASCENDING-LIST + `$FFFF` SENTINEL CONTRACT: the variableTabs list MUST be sorted ascending and `$FFFF`-terminated; the scan reads the leading word of each 4-byte record and treats `$FFFF` as "no more stops -> fall back to one space width." The compare is SIGNED (`bmi`), so real stops are assumed to be on-screen positive positions (`< $8000`). [channel: side-effect (relies on the ruler-format contract)]
- `numberOfTabs` FIELD OVERLOAD: for `equalTabs` the ruler's `numberOfTabs` word is reinterpreted as the fixed pixel pitch, not a count; only `variableTabs` treats it as a count/list-anchor. [channel: internal]
- CARRY-DISCIPLINED GRID LOOP: the equalTabs accumulator keeps carry clear on the fast (`<`) path so the next `adc` is exact with no `clc`, and only re-issues `clc` on the exact-equal path; the loop end-test is the `cmp TextHPos` itself, with no separate 32-bit compare. [channel: internal]
- X PRESERVED, A RETURNS: the routine brackets `phx`/`plx` and returns the new pen X in A; `TextHPos` is the only in/out value and no ruler or width-table state is mutated. [channel: side-effect (none) / output(A)]

## IMPROVEMENT
none

## EVIDENCE
- measure.aii `MoveOverTab` PROC (`Export`): `phx`; `jsr GetTabType`; `cmp #noTabs / beq useSpace`; `cmp #equalTabs / beq doEvenTabs`; else falls into `doTabList`.
- `doTabList`: `jsr GetTabPtr`; `ldy #2`; `@loop lda [TempPtr],y` + `iny`×4; `cmp TextHPos / bmi @loop / beq @loop`; `cmp #$FFFF / bne foundNewPos` (else falls into `useSpace`). Comment: "get the next tab stop (MUST BE ASCENDING !)".
- `useSpace`: `ldy #' ' / lda [WidthTablePtr],y / and #$00FF / clc / adc TextHPos / bra foundNewPos`.
- `doEvenTabs`: `jsr GetTabNumber / sta TempWord`; `lda #0`; `@clear clc`; `@loop adc TempWord / cmp TextHPos / bcc @loop / beq @clear` (comments "fast loop" / "slow loop (extra 2 cycles)").
- `foundNewPos`: `plx / rts`.
- format.aii: `GetTabType` (SetupRulerPtr; `ldy #TERuler.tabType`), `GetTabNumber` (`ldy #TERuler.numberOfTabs`), `GetTabPtr` (`lda #TERuler.numberOfTabs / addl TempPtr` — pointer lands AT the `numberOfTabs` word), all via `SetupRulerPtr`.
- GlobalRecords: `TERuler RECORD 0` = `... tabType ds.w 1 / numberOfTabs ds.w 1 / RecordSize`, with the commented `tabKind ds.w 1` / `tabData ds.w 1` pair documenting the 4-byte per-tab record stride "repeated for each tab."
- GlobalEquates: tab types `DSECT 0` -> `noTabs`/`equalTabs`/`variableTabs`; `TAB equ 9`; `DefaultTabType equ equalTabs`; `DefaultTabValue equ 64`. `WidthTable RECORD -4` puts `charWidth ds.b 256` at offset 0.
- Consumers (measure.aii `MoveOverTab` callers): `OffsetToHPos` (`doTab`), `HPosToOffset` (`doTab`), `AdjustForJust` (`@foundTab`); also referenced by draw.aii and wrap.aii (grep). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against measure.aii/format.aii/GlobalRecords/GlobalEquates.)

## PROVENANCE
GS/OS 6.0.1 GSTextEdit (measure.aii `MoveOverTab`; ruler accessors in format.aii; `TERuler` in GlobalRecords; tab-type equates in GlobalEquates). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the shared three-regime tab-advance kernel behind all TextEdit tab handling). Cross-refs: `prim.hi.flow_layout_locate` (variable-extent accumulation to find the Nth position), `prim.hi.text_metrics_map` / the style width table (space-glyph width source).
