# prim.hi.toggle_attribute_uniform_prescan — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.toggle_attribute_uniform_prescan`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> PASS-2 Toolbox DEPTH owned-redrawn distillation (GS/OS 6.0.1 TextEdit, TEStyleChange). No Apple code copied.
> ROLE: The word-processor "toggle a boolean text attribute over a selection" command (Bold / Italic / Underline / …) done with CORRECT add-vs-remove semantics. Toggling each run independently would leave a partly-bold selection still partly-bold; instead TEStyleChange PRE-SCANS the whole selection to pick ONE direction — remove only if every run already carries all the requested attribute bits, otherwise add — then applies that single decision UNIFORMLY to every run so the selection converges to one state ("smart Bold").

## ALGORITHM
The caller passes `theStyleFlag` (a bitfield of which TEStyle fields to change) plus `theStylePtr` → a TEStyle whose `fontAttr` byte holds the MASK of attribute bits to toggle. The toggle path fires only when `fSwitchAttributes` ($0001) is set, and runs in two phases.

**Phase 1 — PRE-SCAN (decide the direction into `fontAttrFlag`; 0 = remove, -1 = add).**
Initialise `fontAttrFlag := 0`. For each style run the selection covers, read the run's `fontAttr`, `and` it with the mask, and `cmp` against the mask — i.e. test `(runAttr AND mask) == mask` in 8-bit (`shortm`) mode. Equal means "this run already has every requested bit."
- If a run is found where they are NOT equal (a masked bit is missing), `dec fontAttrFlag` → $FFFF (-1) and EARLY-EXIT (`bra @skipSwitch`): the decision is ADD and further scanning cannot change it.
- If every scanned run matches, `fontAttrFlag` stays 0: the decision is REMOVE.

The run set to scan is chosen by the selection's topology, but all three use the SAME test:
- `fSingleStyle` record (`doSingle`): the whole record is a single style, so the "scan" is that one style.
- multi-style range (`notSingle`): loop from `GetSelectionStart`, advancing `TextOffset` by each run's length (`FindStyleInfo` + `GetLongSuperCount`) while `SelectionEnd > TextOffset`.
- caret / empty selection (`setTheNull`): the run scanned is the previous character's style (or the record's active NullStyle); the toggle decision then folds into the typing-attributes path (cross-ref below).

**Phase 2 — UNIFORM APPLY (`makeNewStyle` / `makeNewStyle2`, the `@6` `fSwitchAttributes` block).**
For each run, copy it into `TempStyle`, then load the mask and branch on the pre-scanned direction (`bit fontAttrFlag`):
- `fontAttrFlag` negative → ADD: `TempStyle.fontAttr := TempStyle.fontAttr OR mask`.
- `fontAttrFlag` non-negative → REMOVE: `TempStyle.fontAttr := TempStyle.fontAttr AND (mask EOR $FF)`.
The one `fontAttrFlag` computed in phase 1 is reused for the whole selection: `mainLoop` walks each run with `makeNewStyle` + `AddToStyleList` + `ChangeStyleItem` until `SelectionEnd`, so every run gets the same OR / AND-NOT. A switch (like any non-color change) also clears `noWrapFlag`, forcing a word-wrap reflow because attribute changes can alter glyph metrics; a color-only edit leaves `noWrapFlag = $FFFF` and skips the reflow.

## DATA MODEL
- `theStyleFlag` (word): which fields to change. `fReplaceFont`=$40, `fReplaceSize`=$20, `fReplaceForeColor`=$10, `fReplaceBackColor`=$08, `fReplaceUserData`=$04, `fReplaceAttributes`=$02 (overwrite the whole `fontAttr` byte), `fSwitchAttributes`=$01 (the masked toggle — this primitive). `fSingleStyle`=$2000 is a record-state flag, not a request flag.
- `theStylePtr` → TEStyle; its `fontAttr` byte = the toggle MASK (which attribute bits to add/remove).
- `fontAttrFlag` (word scratch): the toggle DIRECTION carried as a sign — 0 (plus) = remove, $FFFF (minus, -1) = add. The sign bit IS the boolean.
- `TempStyle`: working copy of one run's TEStyle, mutated then stored back / added to the style list.
- `noWrapFlag` (word scratch): $FFFF = no reflow needed, 0 = reflow needed. Initialised $FFFF; cleared by any non-color change.
- `fontAttr`: a single BYTE in TEStyle; all toggle arithmetic is 8-bit.

## INVARIANTS
- UNIFORM DECISION, ADD-DOMINATES: the direction is decided ONCE for the whole selection — REMOVE iff every run already has all masked bits, otherwise ADD — so a mixed selection becomes fully-set and is never left mixed. [channel: input (selection + mask) -> output (style semantics)]
- EARLY-EXIT PRE-SCAN: the multi-run scan bails (`bra @skipSwitch`) at the first run lacking a masked bit, because the decision can no longer be REMOVE. [channel: internal]
- SIGN-BIT DECISION CARRIER: `fontAttrFlag` encodes the choice as 0 = remove / -1 = add and is consumed by `bit fontAttrFlag / bpl`; no separate boolean is kept. [channel: internal]
- 8-BIT MASKED SET/CLEAR: `fontAttr` is a byte; ADD = `OR mask`, REMOVE = `AND (mask EOR $FF)`, all done under `shortm`. [channel: side-effect (style record fontAttr)]
- SWITCH vs REPLACE ARE DISJOINT: `fReplaceAttributes` overwrites the entire `fontAttr` from `theStylePtr`; `fSwitchAttributes` does the pre-scanned masked toggle; the two flag bits select which applies and are handled by separate blocks in `makeNewStyle`. [channel: input flag -> output]
- ONE RULE, THREE TOPOLOGIES: single-style record, multi-style range, and caret all compute `fontAttrFlag` from the identical `(attr AND mask) == mask` test and apply the identical OR / AND-NOT. [channel: internal]
- ATTRIBUTE CHANGE FORCES REFLOW: the switch path clears `noWrapFlag`, so a word-wrap pass runs (metrics may change with bold/etc.); a color-only edit keeps `noWrapFlag = $FFFF` and skips it. [channel: side-effect (layout / reflow)]

## IMPROVEMENT
none

## EVIDENCE
Source: `GSToolbox\TextEdit\highlevel.aii` (CR-terminated; cited by LABEL, source-verified — line numbers drift).
- `TEStyleChange` (`PROCNAME Export`; export slot `dc.l TEStyleChange-1` = TextEdit call $1F): entry rejects `fReadOnly` records, then `and #fSingleStyle / beq notSingle` splits `doSingle` vs `notSingle`.
- `doSingle`: `lda theStyleFlag / and #fSwitchAttributes / beq @skipSwitch`; `SetupStylePtr`; `stz fontAttrFlag`; then the 8-bit test `shortm / ldy #TEStyle.fontAttr / lda [TempPtr],y / and [theStylePtr],y / cmp [theStylePtr],y / longm`; `beq @skipSwitch` (flag stays 0 = remove) else `dec fontAttrFlag` (-1 = add); `@skipSwitch jsr makeNewStyle`; the style is copied back into the list.
- `notSingle` pre-scan (`notSingle` / `@loop` / `@1` / `@skipSwitch`): `stz fontAttrFlag`; `GetSelectionStart`; per-run `FindStyleInfo` + `GetLongSuperCount` advancing `TextOffset`; `SetupStylePtr`; the same `and [theStylePtr],y / cmp [theStylePtr],y` test; on mismatch `dec fontAttrFlag / bra @skipSwitch` (early exit), on match `@1` compares `SelectionEnd` vs `TextOffset` with `bgt @loop`. In-source comment: "if the fontAttrFlag is plus, then we are removing the passed attributes, otherwise we are adding them."
- `setTheNull` caret path (`setTheNull` / `@checkSwitch` / `@skipSwitch`): the same `(TempStyle.fontAttr AND mask) == mask` test on the previous-char / `NullStyle` style, then `makeNewStyle2`; writes back into `NullStyle` and sets `NullStyleActive`.
- Apply block (`makeNewStyle` / `makeNewStyle2`, label `@6`): `lda theStyleFlag / and #fSwitchAttributes / beq @7`; `shortm / ldy #TEStyle.fontAttr / lda [theStylePtr],y` (the mask) `/ bit fontAttrFlag / bpl @removeThem`; ADD path `ora TempStyle+TEStyle.fontAttr`; `@removeThem eor #$FF / and TempStyle+TEStyle.fontAttr`; `@storeIt sta TempStyle+TEStyle.fontAttr / longm / stz noWrapFlag`. The `@5` `fReplaceAttributes` block directly above does the whole-byte overwrite (the disjoint replace semantic).
- `mainLoop` (`mainLoop` label): per-run `FindStyleInfo` + `makeNewStyle` + `AddToStyleList` + `ChangeStyleItem`, looping while `SelectionEnd > TextOffset` — proves the single `fontAttrFlag` is applied to EVERY covered run.
- Flag equates (`GSToolbox\TextEdit\GlobalEquates`): `fSwitchAttributes equ $0001`, `fReplaceAttributes equ $0002`, `fReplaceFont equ $0040`, `fSingleStyle equ $2000`.

## PROVENANCE
GS/OS 6.0.1 TextEdit (`GSToolbox\TextEdit\highlevel.aii`, `TEStyleChange` = TextEdit call $1F; flags in `GlobalEquates`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.null_style_typing_attributes` (the `setTheNull` caret / NullStyle path the toggle decision folds into), `prim.system.field_masked_record_apply` (the `fReplace*` per-field copy that `makeNewStyle` performs alongside the switch block), `prim.hi.common_attribute_reduce` (`TEGetSelectionStyle` — the read-side "is this attribute common to the selection?" dual of this write-side toggle).
