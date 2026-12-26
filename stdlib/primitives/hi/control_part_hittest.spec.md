# prim.hi.control_part_hittest — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_part_hittest`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-C owned-redrawn distillation (GS/OS 6.0.1 Control Manager, scroll-bar CDEF). No Apple code copied.
> ROLE: The control's `testCntl` hit-test — map a point already known to lie in a composite control's frame to ONE part code from the control's fixed vocabulary. For the standard scroll bar the vocabulary is {0 none, 5 up/left arrow, 6 down/right arrow, 7 page-up/left, 8 page-down/right, 129 thumb}. It is the resolver the Control Manager invokes (via the CDEF message table) so FindControl / TrackControl learn WHICH sub-part a click landed on, without the caller knowing the control's internal geometry. Structurally: a live-range short-circuit, then a two-level PtInRect containment split (page region, then thumb), then a coordinate-compare fan-out that names the remaining parts by which edge of the page region the point falls on.

## ALGORITHM
`scroll_hit(ctlPtr, point{y=param, x=param+2}) -> partCode` is dispatched as slot 2 (`testCntl`) of the scroll-bar CDEF task list (`scroll_task_list`). It resolves the part in four stages:

1. LIVE-RANGE GATE. Read `CtlData` as two words — low = total view, high = total data area. If `view >= data` the content fully fits, the bar has no live parts, and it returns 0 immediately (`bcc ok1` continues only when view < data).
2. PAGE-vs-ARROW SPLIT. `check_pt(PageRegion)`: if the point is NOT inside the page region, branch to the arrow classifier (stage 4). Otherwise the point is thumb-or-page.
3a. THUMB. `check_pt(Thumb)`: if inside the thumb rect, return `THUMB_PART` (129 = $81).
3b. PAGE UP vs PAGE DOWN. Read `CtlFlag & DIR_SCROLL` to pick the main axis (0 = vertical → use y=`param` and `Thumb.y1`; 1 = horizontal → use x=`param+2` and `Thumb.x1`). If the point's main-axis coordinate is BEFORE the thumb's leading edge, return `UPP_PART` (7); otherwise `DOWNP_PART` (8). The thumb bisects the page region into page-up and page-down.
4. ARROW CLASSIFIER (`next1`). The point is outside the page region but (by precondition) inside the control frame, so it is an arrow cap. Classify by which page-region edge it fell past: `point.y < PageRegion.y1` → `UP_PART` (5); else `point.y >= PageRegion.y2` → `DOWN_PART` (6); else `point.x < PageRegion.x1` → `UP_PART`; else → `DOWN_PART`. One orientation-agnostic classifier serves both bars: for a vertical bar the page region spans the full width so the x tests never fire; for a horizontal bar it spans the full height so the y tests never fire.

`got_it` copies the accumulated part code from X to A and returns. `check_pt(recOffset)` is the shared containment helper: it pushes `param` (the point) and `ctlRecordBase + recOffset` (the RECT field) and calls `_PtInRect`, then re-runs `dereference` to refresh `Ctlptr` (the toolbox call may have relocated the movable control handle) before returning the boolean.

## DATA MODEL
- Control record (scroll-bar variant) fields consumed, all relative to the dereferenced `Ctlptr`:
  - `CtlData` (LONG, +28) read as a packed word pair {view (lo word), data (hi word)}.
  - `CtlFlag` (byte) — bit `DIR_SCROLL` ($0010): 0 = vertical, 1 = horizontal.
  - `Thumb` (RECT, 8 bytes) and `PageRegion` (RECT, 8 bytes) — the scroll record's tail fields, past `NormalCtlSize`.
- point: `param` (y, word) / `param+2` (x, word) on the manager's direct page (the message argument).
- RECT sub-offsets: `y1`=0, `x1`=2, `y2`=4, `x2`=6 (top, left, bottom, right).
- Part-code vocabulary (equates): `UP_PART`=5, `DOWN_PART`=6, `UPP_PART`=7, `DOWNP_PART`=8, `THUMB_PART`=129 ($81); 0 = no part.

## INVARIANTS
- LIVE-RANGE SHORT-CIRCUIT: when total view >= total data the bar cannot scroll, so EVERY point resolves to part 0 — the hit test refuses to name a part on a dead bar even for a geometrically valid click. [channel: input -> output]
- FIXED PART VOCABULARY WITH AN INDICATOR TAG: the result is one of {0, 5, 6, 7, 8, 129}; the thumb code 129 = $81 deliberately carries bit $80, the "indicator" bit the control track loop keys on (`and #$0080 / bne indicator`) to switch from press-tracking to drag-tracking. The hit test and the tracker agree via that bit, not via a separate lookup. [channel: output]
- TWO-LEVEL CONTAINMENT THEN COORDINATE FAN-OUT: only two `_PtInRect` tests are spent (page region, then thumb); every remaining part (page-up/down, the two arrows) is named by cheap edge compares against the page-region rect, never by more region tests. [channel: internal]
- THUMB BISECTS THE PAGE REGION: page-up vs page-down is decided solely by the point's main-axis coordinate versus the thumb's LEADING edge (`Thumb.y1` vertical / `Thumb.x1` horizontal) — the region between the thumb and each cap is implicit, never stored. [channel: internal]
- ORIENTATION-AGNOSTIC ARROW CLASSIFIER: the arrow branch runs the identical y-above / y-below / x-left / else-x-right ladder for both bar orientations and is correct only because the page region spans the FULL cross-axis, guaranteeing that just one axis's out-of-bounds test can be true. [channel: internal]
- BOUNDED-CONTEXT PRECONDITION: the arrow branch never re-verifies that the point lies within the control frame; it trusts the Control Manager's FindControl/testCntl dispatch to have already established containment, and only resolves WHICH part. A point outside the frame would be misclassified as an arrow. [channel: input]
- HANDLE RE-DEREFERENCE ACROSS THE TOOLBOX CALL: `check_pt` re-runs `dereference` after `_PtInRect` so a compaction during the call cannot leave `Ctlptr` dangling for the next field read. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
ControlMgr `defprocs.asm` (scroll-bar CDEF), source-line-verified against the CR-terminated original by LABEL:
- `scroll_hit proc EXPORT` — header comment enumerates OUT part codes 0/5/6/7/8/129. Live-range gate: `ldy #CtlData / lda [Ctlptr],y / iny / iny / cmp [Ctlptr],y / bcc ok1` then `lda #0 / rts`.
- `ok1`: `ldy #PageRegion / jsr check_pt / beq next1`; `ldy #Thumb / jsr check_pt / ldx #THUMB_PART / tay / bne got_it`.
- Page split: `ldx #UPP_PART / ldy #CtlFlag / lda / and #DIR_SCROLL / bne horizontal`; vertical uses `<param` vs `#Thumb+y1`, horizontal uses `<param+2` vs `#Thumb+x1`; `bcc got_it` (page up) else `inx` (page down = UPP_PART+1 = DOWNP_PART).
- `next1` arrow classifier: `ldx #UP_PART` → `#PageRegion+y1` (`bcc got_it`) → `inx` + `#PageRegion+y2` (`bcs got_it`) → `dex` + `#PageRegion+x1` (`bcc got_it`) → `inx`; `got_it txa / rts`.
- `check_pt` (EXPORT): `pha / lda #param / jsr pushzpage / tya / jsr pushrecord / _PtInRect / jsr dereference / pla / rts`.
- Registration: `scroll_task_list` `DC.W scroll_hit` at index 2, the `testCntl` slot ("Common hit test routine"); dispatched via `jmp (scroll_task_list,x)`.
- Equates (`equates.asm`): `UP_PART`=5, `DOWN_PART`=6, `UPP_PART`=7, `DOWNP_PART`=8, `THUMB_PART`=129; `DIR_SCROLL`=$0010; rect `y1/x1/y2/x2`=0/2/4/6; record offsets `CtlData / CtlFlag / Thumb / PageRegion` (scroll fields past `NormalCtlSize`). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (`GSToolbox/ControlMgr/defprocs.asm`, scroll-bar CDEF `scroll_hit` / `check_pt`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass folded scroll-bar hit-testing into the generic FindControl/testCntl walk and never captured the CDEF-internal part resolver). Cross-refs: `prim.hi.composite_control_part_layout` (`scroll_init` builds the Thumb/PageRegion rects this reads), `prim.hi.control_part_draw_dispatch` (`scroll_draw`'s part table draws the same parts this names), `prim.hi.control_track_loop` (consumes the $80-tagged thumb part code), `prim.hi.zorder_hittest_list` (the FindControl walk that invokes this via `testpart`), `prim.hi.scrollbar_thumb_proportion` (`new_thumb`, the geometry behind the {view,data} pair and Thumb rect).
