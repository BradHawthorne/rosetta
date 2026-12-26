# prim.hi.common_attribute_reduce — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.common_attribute_reduce`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit). No Apple code copied.
> ROLE: One walk over the styled runs a selection covers emits TWO summaries at once. (a) A deduplicated SET of the distinct style records that intersect the selection — a growable handle whose 2-byte prefix is the count, followed by that many packed `TEStyle` records. (b) A COMMON-ATTRIBUTES summary — a 6-bit `commonFlag` word whose set bits mark which style fields are UNIFORM across the whole selection (font-family, size, fore-color, back-color, user-data, attributes), paired with a single `commonPtr` `TEStyle` whose `fontAttr` byte holds the bitwise INTERSECTION of every run's attribute bits. This is exactly the query a font/style ruler or panel consumes to show a value where a field is uniform and "mixed" where it is not. Two different reduction operators run in the same pass: an all-equal test for the SCALAR fields and a running bitwise-AND intersection for the `fontAttr` BITFIELD.

## ALGORITHM
`commonFlag` is seeded to `%111111` (every field assumed uniform) at entry. `IsTheSelectionACaret` splits two paths.

CARET (insertion point): there is exactly one effective style — the record's `NullStyle` when `NullStyleActive` is set, otherwise the style at the caret (with a one-off "step back one offset at a super-run boundary" adjustment via `FindStyleInfo`). `copyAStyle` writes that single record into both the output buffer and `commonPtr`, and `commonFlag` is returned unchanged (`%111111`) — a caret is trivially uniform.

RANGE: size the output buffer down to just its 2-byte count prefix, `styleCount = 0`, and `LockHandle` the record's `StyleList` so run pointers survive the buffer's re-grows. SEED the reference: copy the style at the selection start into `commonPtr` — every scalar comparison below is made against this first run. Then walk runs: `FindStyleInfo` + `SetupStylePtr` point `TempPtr` at the current run's `TEStyle` and return `SuperStart`/`SuperLength`. A dedup scan (`@nextStyle`/`@loop`/`@nextWord`) word-compares `[TempPtr]` against each of the `styleCount` records already in the buffer; a full-record match takes the `noAdd` path (a duplicate adds nothing). A miss takes `mustAdd`, which first REDUCES the run into the common summary, then grows the buffer by `TEStyle.RecordSize`, `copyAStyle`-appends the record, and `inc styleCount`. Advance to the next run at `SuperStart + SuperLength` and loop while `SelectionEnd >` that offset. At the end: `UnlockHandle` the `StyleList`, store `styleCount` into `buffer[0]`, and return `commonFlag`.

The `mustAdd` reduction uses TWO operators keyed on field kind:
- SCALAR fields — `fontFamily` (word @0), `fontSize` (byte @3), `foreColor` (word @4), `backColor` (word @6), `userData` (long @8): compare `[TempPtr].field` vs `[commonPtr].field` (the first run). On ANY inequality, `trb` the matching bit (`fUseFont`/`fUseSize`/`fUseForeColor`/`fUseBackColor`/`fUseUserData`) out of `commonFlag`. `trb` only clears, so once a field is seen to vary it stays non-uniform.
- BITFIELD field — `fontAttr` (byte @2): NOT an all-equal test. If `[TempPtr].fontAttr != [commonPtr].fontAttr`, AND the two and store the result BACK into `[commonPtr].fontAttr`, then clear `fUseAttributes` only when that running intersection has gone empty (`bne` keeps it). So `commonPtr.fontAttr` accumulates exactly the attribute bits shared by ALL runs and `fUseAttributes` records whether that shared set is non-empty. (This is the 7/31/90 Mensch fix that replaced the earlier miscomputed-attributes handling.)

## DATA MODEL
- `TEStyle` record (`RecordSize = $0C`, 12 bytes): `fontID` (long @0) overlaid by `fontFamily` (word @0) + `fontAttr` (byte @2) + `fontSize` (byte @3); `foreColor` (word @4); `backColor` (word @6); `userData` (long @8).
- `commonFlag`: a 6-bit word over `{fUseFont $20, fUseSize $10, fUseForeColor $08, fUseBackColor $04, fUseUserData $02, fUseAttributes $01}`. A SET bit ⇒ that field is uniform across the selection; `%111111` = fully uniform.
- output buffer (`bufferHandle`): `[word styleCount][styleCount × TEStyle]` — the distinct-style SET, grown one `RecordSize` at a time.
- `commonPtr` (caller-supplied out): one `TEStyle`. Scalar fields carry the FIRST run's values (meaningful only where the matching `fUse` bit is set); `fontAttr` carries the AND-intersection of every run's attributes.
- reduction state: `commonPtr` seeded from the first run; `commonFlag` monotonically cleared; `styleCount`.

## INVARIANTS
- TWO SUMMARIES FROM ONE PASS: a single run walk emits both the deduplicated distinct-style SET (buffer) and the common-attributes summary (`commonFlag` + `commonPtr`); neither requires a second traversal. [channel: input (selection over styled runs) -> output (set + common summary)]
- SET BIT ⟺ SCALAR FIELD UNIFORM: for the 5 scalar `fUse` bits, the bit is set on return iff every DISTINCT run's field equalled the first run's; the clear is monotonic (`trb` never sets), so a later coincidental re-match cannot resurrect uniformity. [channel: internal]
- BITFIELD REDUCES BY INTERSECTION, NOT EQUALITY: `fontAttr` is AND-accumulated into `commonPtr.fontAttr`, and `fUseAttributes` clears only when that running intersection becomes empty — so the returned common record's attribute byte is exactly the attributes shared by ALL runs, not the first run's. [channel: side-effect (commonPtr.fontAttr) + output (fUseAttributes)]
- DEDUP BY FULL-RECORD COMPARE ⇒ REDUCTION IS INVARIANT TO DUPLICATES: a run joins the SET only if a word-by-word compare against every already-buffered record fails; because a duplicate produces identical field comparisons it cannot move `commonFlag`, so reducing over the distinct set equals reducing over all runs. [channel: internal]
- CARET ⇒ TRIVIALLY UNIFORM: an insertion-point selection returns exactly one style in BOTH outputs and `commonFlag = %111111`, keeping the two outputs mutually consistent with the range path. [channel: output]
- STYLELIST LOCKED ACROSS THE WALK: the record's `StyleList` handle is locked before the run walk and unlocked at `allDone` (reached on both the normal end and the `memoryError` path), so `TempPtr`/run pointers stay valid while the buffer's `SetHandleSize` grows may move other blocks. [channel: side-effect (heap lock)]

## IMPROVEMENT
none

## EVIDENCE
`TEGetSelectionStyle` PROC in `GSToolbox/TextEdit/highlevel.aii` (TextEdit call $1E; dispatch `dc.l TEGetSelectionStyle-1`). LABEL-cited, source-verified:
- `commonFlag` initialized `lda #%111111 / sta commonFlag`; `IsTheSelectionACaret` gate → `isACaret` vs `notACaret`.
- `isACaret`: `NullStyleActive`/`NullStyle` vs `GetSelectionStart`/`FindStyleInfo`/`SetupStylePtr`; `copyAStyle` into the buffer then `movl commonPtr,DestPtr` + `copyAStyle`; falls to `reallyDone` returning `commonFlag` unchanged.
- `notACaret`: buffer `SetHandleSize` to 2, `stz styleCount`, `LockHandle` the `StyleList`; seed `commonPtr` from the first run (`GetSelectionStart`/`FindStyleInfo`/`SetupStylePtr`/`copyAStyle`); `bra enterLoop`.
- `mainLoop`/`enterLoop`: `DerefHandle` buffer + `adc #2` → `MemoryPtr`; dedup scan `@nextStyle` (`cpx #0 / beq mustAdd`) / `@loop` (`lda [TempPtr],y / cmp [MemoryPtr],y`) / `@nextWord` up to `#TEStyle.RecordSize`.
- `noAdd`: `addl SuperStart,SuperLength,TextOffset`; `TERecord.SelectionEnd` `cmpl TextOffset` `bgt mainLoop`.
- `mustAdd`: scalar compares `[TempPtr]` vs `[commonPtr]` with `trb commonFlag` of `#fUseFont` (offset 0 word), `#fUseSize` (`ldy #TEStyle.fontSize`, `shortm`), `#fUseForeColor` (`ldy #TEStyle.foreColor`), `#fUseBackColor` (`ldy #TEStyle.backColor`), `#fUseUserData` (`ldy #TEStyle.userData`, low+high word); then the `fontAttr` special case (comment "7/31/90 Mensch"): `ldy #TEStyle.fontAttr` / `and [commonPtr],y` / `sta [commonPtr],y` / `bne @6_2` / `@clearIt lda #fUseAttributes / trb commonFlag`. Then `GetHandleSize` + `adc #TEStyle.RecordSize` + `SetHandleSize` (`bcs memoryError`) + `copyAStyle` + `inc styleCount` + `brl noAdd`.
- `allDone`: `UnlockHandle` the `StyleList`; `Deref bufferHandle` + `sta [MemoryPtr]` stores `styleCount` into `buffer[0]`; `reallyDone`: `lda commonFlag / sta ReturnSpace,s`.
- `TEStyle RECORD` layout and the `fUse*` equates (`fUseFont $0020`..`fUseAttributes $0001`, header "equates for the selectionStyle flag word") in `GSToolbox/TextEdit/GlobalRecords` and `GlobalEquates`.

## PROVENANCE
GS/OS 6.0.1 TextEdit (`GSToolbox/TextEdit/highlevel.aii`, `TEGetSelectionStyle` = TextEdit call $1E). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the selection-style reduction the first pass missed). Cross-refs: `FindStyleInfo` / `SetupStylePtr` (the per-run `TEStyle` lookup this walks, a separate primitive), `growable_output_handle` (the `SetHandleSize`-and-re-`DerefHandle` buffer grow the distinct-set uses), `flow_layout_locate` (the `SuperStart + SuperLength` run advance).
