# prim.hi.null_style_typing_attributes — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.null_style_typing_attributes`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit). No Apple code copied.
> ROLE: TextEdit's "typing attributes" engine — a single-slot, per-record PENDING-FORMAT latch for the empty (caret) selection. When nothing is selected there is no text to re-style, so a format change (or an insert/delete) at the caret instead stashes a whole TEStyle into the record's `NullStyle` field and flips `NullStyleActive`. The very next text typed/inserted at that caret is stamped with that pending style; a query of the caret's style reports it; and any selection change, click, or committed edit clears it. This is what lets you place a caret in the middle of styled text, press Bold, and have only the letters you then type come out bold.

## ALGORITHM
Two per-TERecord fields form the latch: `NullStyleActive` (a word, $0000 = ignore / $FFFF = live) and `NullStyle` (a full inline `TEStyle`). Every seeding path requires the selection to be a caret (`IsTheSelectionACaret`) — a ranged selection edits real runs and never arms the latch. The multi-style gate (`GetTEHighFlags` & `fSingleStyle` == 0) is enforced by only the two format/insert seeds (`TEStyleChange` `beq notSingle`, `ReplaceStyles` `bne skipNull`); the DELETE seed (`key.aii doIt`) gates on editability (`fReadOnly`) and the caret alone, so a single-character caret delete arms the latch even in a single-style record. (There it does no harm: the next edit's `ReplaceStyles` short-circuits on `fSingleStyle` and clears the latch unconsumed.)

PRODUCE (three seeding paths):
1. Explicit format at the caret — `TEStyleChange` reaches `notSingle`, tests `IsTheSelectionACaret`, and branches to `setTheNull`. It seeds a scratch `TempStyle` from the PREVIOUS character (`GetSelectionStart`, decrement `TextOffset` by one, `FindStyleInfo`) — or, if `NullStyleActive` is already set, from the current `NullStyle` (so successive changes accumulate on one latch). It applies the requested field deltas through `makeNewStyle2` (running the `fSwitchAttributes` add-vs-remove prescan first), copies `TempStyle` back into `NullStyle`, and writes `NullStyleActive = $FFFF`.
2. Insertion — `ReplaceStyles` (entry, reached from `ReplaceText`): before doing the style-list surgery, if not `fSingleStyle` and `IsTheSelectionACaret`, it snapshots the CURRENT style (`FindStyleInfo` + `SetupStylePtr`, copy `TEStyle.RecordSize` bytes into `NullStyle`) and sets `NullStyleActive = $FFFF`, so text inserted at a bare caret inherits the caret's own style rather than the following run's.
3. Deletion — `key.aii` `doIt` (shared by `doLeftDelete`/`doRightDelete`): when the removed span is exactly one character, it copies that character's style into `NullStyle` and sets the active flag — but DEFERRED: it pushes a $0000 placeholder, conditionally rewrites it to $FFFF on the stack, runs `RemoveText`, then stores the stacked value into `NullStyleActive`. The deleted character's format is thereby carried forward as the typing attribute.

CONSUME (two paths, each gated on `NullStyleActive` being set — tested via the sign bit, `bmi`/`bpl`):
1. Stamp the inserted run — `ReplaceStyles` `useNullStyle`: after the text is in, if `NullStyleActive` is negative it sets `SuperLength = InputTextLength`, points at `NullStyle`, and calls `AddToStyleList` + `ChangeStyleItem` to apply the pending style to exactly the newly inserted run.
2. Report the caret's style — `TEGetSelectionStyle` `isACaret` `@useNull`: if `NullStyleActive` is set it returns `NullStyle` to the caller instead of the surrounding text's style, so a ruler/menu reflects what the NEXT character will be.

CLEAR (`ClearNullStyle`, record.aii): stores 0 into `NullStyleActive` and MUST leave the carry flag untouched, because it is reached by `brl` tail-calls that carry the edit's error state in C. `ReplaceStyles` falls into it on every completed edit; the `key.aii` edit paths clear at `extendIt` before extending a selection; `selection.aii` clears after a click; `moveToACaret` clears only when the caret actually moved (a no-op move keeps the pending style).

## DATA MODEL
- `NullStyleActive` — `ds.w 1`; $0000 = don't use the null style, $FFFF = use it. Treated as a sign flag (`bmi`/`bpl`), never an equality compare.
- `NullStyle` — `ds TEStyle`; a full inline style record {fontID/fontFamily, foreColor, backColor, userData, fontAttr, …}, `TEStyle.RecordSize` bytes, always copied whole (word-by-word loops), never patched field-wise.
- gate: the `fSingleStyle` high flag (`GetTEHighFlags`) — single-style records have no per-run styles, so the format/insert seeds and the consume/clear paths short-circuit (`skipNull` / clear-and-exit); the DELETE seed alone ignores this flag, so it can still arm a stray latch that the next edit clears.
- `TempStyle` — a scratch `TEStyle` staging buffer where a producer builds the new null style (seed → apply deltas) before committing it to `NullStyle`.

## INVARIANTS
- SINGLE-SLOT LATCH, NOT A STACK: there is exactly one pending style per TERecord; every producer overwrites `NullStyle` wholesale and re-arms `NullStyleActive` — no history, no nesting. [channel: internal]
- CARET PRECONDITION (MULTI-STYLE for the format/insert seeds only): every seed requires `IsTheSelectionACaret` — a ranged selection edits real runs and never arms the latch. The `fSingleStyle` == 0 gate is additionally enforced by the format seed (`TEStyleChange`) and the insert seed (`ReplaceStyles`) but NOT by the delete seed (`key.aii doIt`, gated on `fReadOnly` + caret only); a single-char caret delete therefore arms the latch even in a single-style record, where the next edit clears it unconsumed. [channel: internal]
- SEED FROM THE PREVIOUS CHARACTER: the explicit-format seed reads the style of the char BEFORE the caret (`TextOffset` decremented before `FindStyleInfo`), matching the platform convention that new text inherits the character to its left. [channel: internal]
- CLEAR PRESERVES CARRY: `ClearNullStyle` must not disturb the carry flag (the source comment says so explicitly) because it is entered by `brl` tail-calls that return the edit's memory-error state in C. [channel: side-effect]
- CONSUME-THEN-CLEAR: an insert that stamps the null style (`useNullStyle`) falls directly into `ClearNullStyle`; the latch never outlives the single edit that consumes it. [channel: internal]
- SELECTION-CHANGE INVALIDATES: a click (`selection.aii`) or a caret move that changes the offset (`moveToACaret`) clears the latch; only a no-op move preserves it — so pending attributes are bound to one fixed insertion point. [channel: side-effect]
- QUERY REFLECTS PENDING, NOT NEIGHBOR: at a caret, `TEGetSelectionStyle` returns `NullStyle` when armed, so the UI shows what the next character WILL be rather than the surrounding run's style. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
- `GlobalRecords`: `NullStyleActive ds.w 1` ("$0000 = don't use the null style, $FFFF = use the null style") and `NullStyle ds TEStyle` ("the style for the null selection") field definitions.
- text.aii `ReplaceStyles` PROC: the entry snapshot — `GetTEHighFlags`/`fSingleStyle` gate → `IsTheSelectionACaret` → `FindStyleInfo` + `SetupStylePtr` + the `@loop` copy into `TERecord.NullStyle` + `NullStyleActive = $FFFF`; the `useNullStyle` consume path (`movl InputTextLength,SuperLength`, `adc #TERecord.NullStyle`, `AddToStyleList`, `ChangeStyleItem`); and the `brl ClearNullStyle` at every exit (`@clearNull`, `useNullStyle`, `memoryError`, `done`). Reached from `ReplaceText` via `jsr ReplaceStyles`.
- highlevel.aii `TEStyleChange`: `notSingle` → `IsTheSelectionACaret` → `setTheNull`; the previous-char seed (`GetSelectionStart`, `dec TextOffset`, `FindStyleInfo`); the `NullStyleActive` test choosing `@useNull` (copy existing `NullStyle` into `TempStyle`) vs `@useSuper` (`copyStyleIntoTemp`); `makeNewStyle2` with the `fSwitchAttributes` prescan; the `@loop2` write-back into `TERecord.NullStyle` + `NullStyleActive = $FFFF`. Helpers `copyStyleIntoTemp` and `makeNewStyle`/`makeNewStyle2`.
- highlevel.aii `TEGetSelectionStyle` `isACaret`: `@useNull` reads `TERecord.NullStyleActive` and, when set, returns a pointer to `TERecord.NullStyle` instead of the surrounding style (`@notNull` path).
- key.aii `doIt` (`doLeftDelete`/`doRightDelete`): single-char (`SuperLength` == 1) snapshot into `TERecord.NullStyle` with the DEFERRED `NullStyleActive` write (stacked `$0000`/`$FFFF` at `1,s`, stored after `RemoveText`); `extendIt` and the edit paths `jsr ClearNullStyle`; `moveToACaret` clears only when the selection actually changed (`@skipClear` keeps it otherwise).
- record.aii `ClearNullStyle` PROC: `ldy #TERecord.NullStyleActive` / `lda #0` / `sta [RecordPtr],y`, guarded by the comment "this MUST NOT change the state of the carry flag !!!".
- selection.aii: `jsr ClearNullStyle` with the comment "after a click, don't use the null style".
- (Verified against GSToolbox/TextEdit by label, 2026-07-07; the CR-terminated sources were traced by routine label, not line number.)

## PROVENANCE
GS/OS 6.0.1 TextEdit (highlevel.aii `TEStyleChange`/`TEGetSelectionStyle`, text.aii `ReplaceStyles`/`ReplaceText`, key.aii delete + caret-move paths, record.aii `ClearNullStyle`, GlobalRecords `NullStyle`/`NullStyleActive`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Folds in `prim.hi.caret_pending_style` (the `TEStyleChange` `setTheNull` seed = producer #1 of this same latch). Cross-refs: `prim.system.field_masked_record_apply` (the `makeNewStyle2` field-masked style patch that builds the pending style), `prim.hi.common_attribute_reduce` (the sibling caret-vs-range branch in `TEGetSelectionStyle`).
