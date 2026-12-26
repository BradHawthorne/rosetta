# prim.system.nochange_field_sentinel — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.nochange_field_sentinel`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 List Manager). No Apple code copied.
> ROLE: A partial-update calling convention for a multi-field "set" call: each mutable field in a fixed parameter block carries an in-band "leave this field UNCHANGED" sentinel, so a caller can rewrite an arbitrary SUBSET of a record's fields in one call without a read-modify-write. The sentinel is the all-ones value ($FFFF for a word field, $FFFFFFFF for a long/pointer field) — chosen deliberately because 0 is a LEGAL value for every field, so 0 cannot double as "skip". The List Manager's `NewList2` ($161C) is the reference: it batches size / first-shown / list-ref / draw-proc into one call and writes only the non-sentinel fields. One subtlety this primitive captures: a "no-change" branch is not always a pure skip — the first-shown-item field re-validates against the (possibly shrunken) list and re-derives a coherent value rather than touching nothing.

## ALGORITHM
One call receives a fixed parameter block — `{CtlHandle:long, ListSizeR:word, ListRefDiscriptorR:word, ListRefR:long, ListStartR:word, DrawPtrR:long}` — addressed off direct page via per-field equates. The routine derefs the target control handle, snapshots its visibility and forces it invisible (`flipVis`) so the whole batch of edits paints once, then walks the mutable fields in declared order, guarding each with its width-appropriate sentinel test:
1. **ListSizeR (word):** `cmp #$FFFF / beq GoOn1` — on sentinel, skip; else store the new data size into `CtlData+2` and forward to `_SetCtlParams`, passing `$FFFF` for the VIEW size — i.e. the SAME sentinel is re-used downstream to mean "keep the view size" — so the paired scroll bar stays consistent.
2. **ListStartR (word):** `cmp #$FFFF / bne store1` — a real value goes straight to `_SetCtlValue`. The sentinel (no-change) branch is NOT a pure skip: it computes `dataSize − viewSize`, compares that to the live `CtlValue`, and if the current first-shown item now runs past the end (the list shrank) it backs the value up by one, with a guard (added 5-Aug-91) that never lets the value become 0.
3. **ListRefR (long):** `ldx <ListRefR+2 / cpx #$FFFF / beq GoOn3` — the sentinel is tested on the HIGH word only; else store the long pointer into `CtlList` and fold the 2-bit `ListRefDiscriptorR` into the low bits of `ctlMoreFlags` (`and #$FFFC / ora`). ListRefDiscriptorR is not independently guarded — it rides along only when the ref changes.
4. **DrawPtrR (long):** `ldx <DrawPtrR+2 / cpx #$ffff / beq GoOn4` — again the HIGH word is the discriminant; else store the long into `ctlMemDraw`. A 4-Jan-91 fix changed this test from `CMP` (accumulator) to `CPX` (X = high word) so that passing `$FFFFFFFF` for the draw proc actually leaves it unchanged — proving the long-field sentinel MUST read the high word.

Finally it restores visibility (`flipVis` back if it was visible) and INVALIDATES the control rect rather than redrawing inline, so the edits fold into the normal update cycle.

## DATA MODEL
- Fixed parameter block, DP-addressed via equates (L2801-2811): `CtlHandle` (long), `ListSizeR` (word), `ListRefDiscriptorR` (word), `ListRefR` (long), `ListStartR` (word), `DrawPtrR` (long).
- Sentinel encoding is WIDTH-dependent: a word field signals no-change with `$FFFF`, tested against the accumulator (`CMP`); a long/pointer field signals no-change with high word `$FFFF` (canonically the whole pointer `$FFFFFFFF`), tested against X (`CPX`). 0 is deliberately excluded as the sentinel because 0 is a legal value for size / first-shown / ref / draw-proc.
- `ListRefDiscriptorR` is not sentinel-guarded on its own; it is a 2-bit descriptor consumed only when `ListRefR` is non-sentinel, and it rewrites only the low 2 bits of `ctlMoreFlags`.
- No error channel: `OUT: None`. An out-of-range first-shown item is silently clamped, never rejected.

## INVARIANTS
- SENTINEL IS $FFFF, NOT 0 (0 IS A LEGAL VALUE): the "leave unchanged" marker is the all-ones value precisely because every field (size, first-shown, list-ref, draw-proc) can legitimately be 0, so 0 cannot be overloaded as "skip". [channel: input (parameter block) -> side-effect (which fields mutate)]
- WIDTH-DEPENDENT SENTINEL TEST: word fields test the whole word (`$FFFF` via `CMP` A); long/pointer fields test ONLY the high word (`$FFFF` via `CPX` X), so a "leave unchanged" pointer is `$FFFFxxxx` (canonically `$FFFFFFFF`). The 4-Jan-91 `CMP`->`CPX` fix at `GoOn3` is the proof-of-obligation: reading the low word instead of the high word broke the pointer sentinel. [channel: internal]
- NO-CHANGE IS NOT ALWAYS A PURE SKIP: the first-shown (`ListStart`) no-change branch still re-validates the current value against the possibly-shrunken list and backs it up (never to 0), so "unchanged intent" resolves to a re-derived COHERENT value, not literally-untouched state. [channel: side-effect (control-value coherence)]
- SENTINEL IS COMPOSABLE ACROSS SET-CALLS: when `ListSize` IS supplied, the nested `_SetCtlParams` invocation re-uses the identical `$FFFF` sentinel to mean "keep the view size", so the convention propagates down the manager's own layered set-calls rather than being local to one entry point. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`listmgr.asm` `NewList2 PROC` (label `NewList2`, ~L2799-2949): the DP equates for the parameter block (L2801-2811); the four sentinel gates — `cmp #$FFFF / beq GoOn1` (ListSize, L2851-2852), `cmp #$FFFF / bne store1` (ListStart, L2876-2877), `ldx <ListRefR+2 / cpx #$FFFF / beq GoOn3` (ListRef, L2915-2917), `ldx <DrawPtrR+2 / cpx #$ffff / beq GoOn4` (DrawPtr, L2936-2939). The `pea $FFFF ;same view size` forward into `_SetCtlParams` (L2856). The ListStart revalidation path (L2879-2906) plus the 5-Aug-91 `bne @1 / inc a` don't-set-zero guard (L2898-2904). The design rationale is stated in the routine's change history: "Use $FFFF to indicate that a field should not change (rather than zero) since zero can be valid entry for some fields" (4-Jan-89, Steven Glass & Konstantin Othmer, L2783-2784), and the long-field fix "At NewList2 label GoOn3, there was CMP where we wanted a CPX ... passing $FFFFFFFF as the drawProcPtr wouldn't leave it unchanged ... originally intended & it's a nice feature" (4-Jan-91, DAL, L219-222, applied at L2938). The toolbox call number is `DC.L NewList2-1 ;$161C` (L487). Source-line-verified against the CR-terminated original (labels authoritative; line numbers approximate).

## PROVENANCE
GS/OS 6.0.1 List Manager (`listmgr.asm`, `NewList2` / call `$161C`). Apple 1988-92 (convention introduced 4-Jan-89 by Steven Glass & Konstantin Othmer; long/pointer sentinel corrected `CMP`->`CPX` 4-Jan-91 and the first-shown zero-guard added 5-Aug-91, both by Dave Lyons). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: the word sentinel is the same `$FFFF` "keep this field" convention `_SetCtlParams` uses for its view-size argument — composed here rather than re-invented.
