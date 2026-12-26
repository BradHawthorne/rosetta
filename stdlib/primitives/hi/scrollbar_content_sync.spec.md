# prim.hi.scrollbar_content_sync — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.scrollbar_content_sync`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 GSTextEdit, scroll.aii). No Apple code copied.
> ROLE: Keep a proportional vertical scroll bar in lock-step with the document's live content metrics. After any edit or view-geometry change the routine recomputes the scroll RANGE from `TotalHeight` and the view height, reconciles the current position against the new range, and pushes the {viewSize, dataSize, value} proportional-thumb parameters into the Control Manager. Two co-located variants share one tail: `ResetScrollBar` keeps the on-screen text GLUED (it scrolls content when the document shrinks under the caret) and updates the bar idempotently; `RecalcScrollBar` CLAMPS the stored position, re-anchors the pixel top, and unconditionally re-syncs both the thumb range and the thumb value. All scroll metrics live in CHUNKS (units of `VertScrollAmount`), not pixels — pixels are converted in only at scroll/draw time.

## ALGORITHM
Both entry points (`ResetScrollBar`, `RecalcScrollBar`) run the same four-step spine and diverge only on position reconciliation:

1. **Gate** — `checkForNoScroll`: if `TERecord.TextFlags+2 & fNoScroll` is set, pull one return address off the stack and RTS, so the caller's caller regains control and the whole sync is skipped.
2. **Range** — `maxPix = TotalHeight + ViewRect.top − ViewRect.bottom` (32-bit A/X), i.e. `TotalHeight − viewHeight`. If the high word is ≥ `$8000` (negative — content fits the view) clamp `max = 0`; otherwise `DivideByScrollAmount` converts `maxPix` to chunks (ceiling). Store the result into `TERecord.VertScrollMax` (`SetRecordLong`).
3. **Reconcile position** (the divergence):
   - `ResetScrollBar`: `delta = newMax − VertScrollPos`. If `delta ≥ 0`, nothing to do. If `delta < 0` (the position sits past the new max because the document shrank), `NegateAX` → `MultiplyByScrollAmount` yields the pixel distance and `ScrollByAmount` physically slides the visible text down to keep the view filled — computing a `DrawRect` band so only the newly exposed strip repaints. `VertScrollPos` is corrected as a SIDE EFFECT of the scroll, not written directly.
   - `RecalcScrollBar`: compare `VertScrollPos` against `newMax`; if the stored position exceeds the max, CLAMP it — write `max` back into `VertScrollPos` in the record. No content scroll.
4. **Sync the bar** — `fixTheBar` (shared tail): `GetVertScrollBar`; if no vertical scroll bar control exists, skip. Else compute `viewSize = (ViewRect.bottom − ViewRect.top) / VertScrollAmount` (ceiling, in chunks) and `dataSize = clamp_to_word(max) + viewSize` (the scrollable extent PLUS the view, so `viewSize/dataSize` is the proportional thumb fraction). `max` is a long but `dataSize`/`viewSize` are word-sized control fields, so a nonzero high word saturates to `$FFFF`.
   - `ResetScrollBar` tail: IDEMPOTENT — read the control's live `viewSize`/`dataSize`; `_SetCtlParams` only if either changed.
   - `RecalcScrollBar` tail: unconditional `_SetCtlParams(dataSize, viewSize)` AND `_SetCtlValue(VertScrollPos)` to move the thumb, THEN `resetTheTop`: `MultiplyByScrollAmount` turns `VertScrollPos` back into pixels, walks the `LineSuper` line-map summing line heights to find which text offset that pixel lands on, and writes `TopTextVPos` + `SetScreenTopOffset`.

`DivideByScrollAmount` (`_LongDivide` by `VertScrollAmount`) rounds the quotient UP when the remainder is nonzero (`incl a`, returns carry clear) and returns carry set on an exact division — a partial trailing line always counts as a full chunk. `MultiplyByScrollAmount` (`_LongMul` by `VertScrollAmount`) is its exact inverse.

## DATA MODEL
- `TERecord.TotalHeight` (long, pixels): full laid-out content height (produced by the reflow engine).
- `TERecord.ViewRect.top` / `.bottom` (word, pixels): the visible window band; `viewHeight = bottom − top`.
- `TERecord.VertScrollAmount` (word, pixels): the scroll granularity — pixels per chunk; the single divisor/multiplier that ties the pixel and chunk domains.
- `TERecord.VertScrollMax` (long, chunks): maximum scroll position.
- `TERecord.VertScrollPos` (long, chunks): current scroll position.
- `TERecord.TopTextVPos` (pixels): pixel offset of the first on-screen line; re-anchored by `resetTheTop`.
- `TERecord.TextFlags+2`: carries the `fNoScroll` bit.
- `CtrlRecord.viewSize` / `.dataSize` / `.ctlValue` (word): the vertical scroll bar's proportional-thumb parameters and value.

## INVARIANTS
- METRICS LIVE IN CHUNKS, NOT PIXELS: `VertScrollMax`, `VertScrollPos`, and the control's `viewSize`/`dataSize`/`value` are all in units of `VertScrollAmount`; only `TotalHeight`, `ViewRect`, and `TopTextVPos` are pixels. Conversions cross the boundary ONLY via `Divide`/`MultiplyByScrollAmount`, and the divide CEILINGS so a partial trailing line counts as a whole chunk. [channel: internal]
- RANGE = CONTENT MINUS VIEW, FLOORED AT ZERO: `VertScrollMax = max(0, TotalHeight − viewHeight)` in chunks; a document that fits the view yields max 0 (no scrolling possible). [channel: side-effect (VertScrollMax field)]
- PROPORTIONAL DATA RANGE: `dataSize = clamp_word(max) + viewSize`, so the thumb's `viewSize/dataSize` ratio equals visible-over-total; the data range is the scrollable extent PLUS the view, never just the max. [channel: side-effect (CtrlRecord.viewSize/dataSize via _SetCtlParams)]
- POSITION NEVER EXCEEDS RANGE — BUT THE FIX DIFFERS: `ResetScrollBar` keeps the text glued by SCROLLING content when `pos > newMax` (document shrank), whereas `RecalcScrollBar` CLAMPS the stored `VertScrollPos` to `max` and re-anchors `TopTextVPos`; both guarantee `VertScrollPos ≤ VertScrollMax` on exit. [channel: side-effect (VertScrollPos + on-screen content)]
- IDEMPOTENT BAR UPDATE (Reset path): `_SetCtlParams` is issued only when the control's live `viewSize`/`dataSize` actually differ from the freshly computed pair — no redundant Control-Manager mutation, no flicker. [channel: side-effect (Control Manager)]
- fNoScroll SHORT-CIRCUIT: when the record's `fNoScroll` flag is set the entire sync is bypassed by a return-address pull (the routine's caller is skipped, not merely early-returned). [channel: internal control-flow]
- NO-BAR TOLERANCE: if the record has no vertical scroll bar (`GetVertScrollBar == 0`) the bar-sync tail is skipped, yet `VertScrollMax` and `VertScrollPos` are still reconciled in the record. [channel: side-effect gate]

## IMPROVEMENT
none

## EVIDENCE
`scroll.aii` (GSTextEdit). `ResetScrollBar` PROC (Export): `checkForNoScroll` gate; `TotalHeight` (`GetRecordLong`) `+ ViewRect.top − ViewRect.bottom`; `cpx #$8000 / blt @notZero` clamp-to-0; `DivideByScrollAmount`; `PushAX / SetRecordLong VertScrollMax`; delta `= newMax − VertScrollPos` then the `NegateAX / MultiplyByScrollAmount / ScrollByAmount` content-glue path with a computed `DrawRect`. `fixTheBar` (Reset copy): `GetVertScrollBar` guard; `viewSize` via `DivideByScrollAmount(ViewRect.bottom − top)`; `dataSize = TempLong(word-clamped) + viewSize`; the `cmp CtrlRecord.viewSize` / `cmp CtrlRecord.dataSize` compare-before-`@setIt` idempotent `_SetCtlParams`. `RecalcScrollBar` PROC (Export): identical range math; `SetRecordLong VertScrollMax`; the `bpl @noClip` else clamp writing `max` into `VertScrollPos`; `fixTheBar` (Recalc copy) unconditional `_SetCtlParams` + `_SetCtlValue(VertScrollPos)`; `resetTheTop` → `MultiplyByScrollAmount` + `LineSuper`/`FindSuperInfo` walk + `SetScreenTopOffset`. `DivideByScrollAmount` PROC (`_LongDivide` by `TERecord.VertScrollAmount`; `incl a` ceil on nonzero remainder, carry = exact) and `MultiplyByScrollAmount` PROC (`_LongMul`). `checkForNoScroll` PROC (`TextFlags+2 & fNoScroll`; `pla` return-guard). Word-clamp of `dataSize`: `TempLong+2` nonzero → `lda #$FFFF`. Source-line-verified against the CR-terminated original (labels, not line numbers).

## PROVENANCE
GS/OS 6.0.1 GSTextEdit (gsToolbox / scroll.aii; Dave Good — "Cleaned up comments for final release", 30 May 89). Apple 1988-89. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07; the sparse first pass indexed only the `ScrollActionProc` part-code dispatch, not the content↔bar reconciliation engine). Cross-refs: `prim.hi.incremental_reflow` (produces the `TotalHeight` this consumes); `prim.hi.document_scroll_reanchor` (the `ScrollByAmount` clip→scroll→re-anchor executor that `ResetScrollBar`'s content-glue path literally calls when the document shrinks under the caret); `prim.hi.scroll_line_quantize_map` (the `TEScroll` value↔line↔pixel quantum sibling that documents the same range formula, `dataSize = max + viewSize`, and the `resetTheTop` pixel-walk); `prim.hi.scrollbar_thumb_proportion` (the Control Manager scroll-bar defproc that renders these `{viewSize,dataSize,value}` params into proportional thumb geometry); `prim.hi.viewport_scroll_model` (the Window Manager standard-document WDEF action proc `TaskScroll` — scroll-bar-value↔window-content-origin coupling, NOT a Control-Manager routine); `prim.hi.scrolling_list_viewport` (the List Manager analog of the same content↔bar sync).
