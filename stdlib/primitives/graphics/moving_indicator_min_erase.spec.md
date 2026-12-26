# prim.graphics.moving_indicator_min_erase — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.moving_indicator_min_erase`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, scroll-bar defproc). No Apple code copied.
> ROLE: The minimal-erase repaint for a sliding indicator (the scroll-bar thumb). When the indicator moves to a new value, DO NOT erase the whole old indicator and redraw. Instead compute the 1-D interval difference of {old thumb} MINUS {new thumb} along the single moving axis, background-fill ONLY that exposed sliver, then draw the new thumb on top. The band the two positions share is never erased — so the still-covered pixels do not flicker, and the fill cost shrinks from "whole thumb" to "the delta only". A single translation of an equal-size rect always yields one contiguous sliver, so clipping one edge of the old rect is sufficient; when the two positions do not overlap at all, the whole old rect is erased.

## ALGORITHM
`move_thumb` (the scroll bar's NewValue handler, ctl-message 9) runs, in order:
1. Throttle the repaint rate (`_WaitUntil` against `lastScrollTime` + `MinScrollDelay`) — see `prim.system.min_interval_throttle`; not part of this primitive.
2. Clamp/validate the incoming value against `CtlData` (view size) and `CtlData+2` (data size): max = dataSize − viewSize; if the new value exceeds it, extend dataSize to viewSize+value so the value stays legal (`@MaxOK`).
3. `jsr new_thumb` — recompute the thumb geometry (see `prim.hi.scrollbar_thumb_proportion`). Inside `new_thumb`: pick the moving-axis `offset` (0 for a vertical bar, 2 for a horizontal bar, from the `DIR_SCROLL` flag); `lop2` snapshots the CURRENT (old) thumb rect from the `Thumb` field into `trect`; it then writes the freshly computed thumb back into the `Thumb` field.
4. `jsr scrollState`; `bcs exit1` — bail if the bar is not drawable (no erase, no draw).
5. `CMsetrect2 Thumb+x2` reloads `rect` = the NEW thumb; `SetUpColor` selects the bar's color table.
6. **The minimal-erase core** — a one-dimensional interval clip on the moving axis (`x = offset`):
   - `lda rect+y1,x` / `cmp trect+y1,x` — compare new leading edge to old leading edge.
   - `beq noerase` — equal ⇒ the indicator did not move ⇒ erase nothing.
   - `bcc skip2` — new < old ⇒ the thumb slid toward the front (up / left):
     - `lda rect+y2,x` (new trailing edge) `cmp trect+y1,x` (old leading edge); if new-trailing < old-leading the rects are disjoint (`bcc erase` ⇒ erase the whole old rect); otherwise `sta trect+y1,x` clips the old rect's leading edge up to the new trailing edge, leaving `trect` = the back sliver `[new_trail .. old_trail]` now uncovered.
   - else new > old ⇒ the thumb slid toward the back (down / right):
     - `cmp trect+y2,x` (new leading vs old trailing); if new-leading ≥ old-trailing the rects are disjoint (`bcs erase` ⇒ erase the whole old rect); otherwise `sta trect+y2,x` clips the old rect's trailing edge down to the new leading edge, leaving `trect` = the front sliver `[old_lead .. new_lead]` now uncovered.
   - Only the moving-axis coordinates of `trect` are ever touched; the two cross-axis coordinates keep the old thumb's full thickness, so the sliver spans the whole width/height of the track.
7. `erase`: `set_patt` with the `PageRgnColor` entry (the page-track background pattern — see `prim.graphics.pattern_synth`) and `_FillRect trect` — paint out just the exposed sliver.
8. `noerase` / after-erase: derive the thumb's draw state (selected iff `CtlHilite == THUMB_PART`, always active), then `jsr draw_thumb` — the new thumb is drawn LAST, on top of the untouched overlap band.

## DATA MODEL
- `offset` (DP word): moving-axis selector — 0 for a vertical bar, 2 for a horizontal bar (set in `new_thumb` from `CtlFlag & DIR_SCROLL`). Added to a rect field offset it picks the leading/trailing coordinate on the axis of travel.
- Rect field equates (Control Manager `equates.asm`): `y1=0, x1=2, y2=4, x2=6`. Thus `+y1,offset` = leading edge on axis (top for vert / left for horiz); `+y2,offset` = trailing edge (bottom / right).
- `trect` (DP rect): the OLD thumb rect, snapshotted by `new_thumb`'s `lop2`; after the clip it holds exactly the sliver to erase.
- `rect` (DP rect): the NEW thumb rect, reloaded from the updated `Thumb` field.
- `PageRgnColor` (=12): index into the control's color table for the page-track background pattern/color used to fill the sliver.
- `THUMB_PART` (=129): part code compared against `CtlHilite` to mark the redrawn thumb selected.

## INVARIANTS
- MINIMAL SLIVER = OLD ∖ NEW ON ONE AXIS: the erased region is precisely {old thumb} minus {new thumb} measured along the single axis of travel; the shared band is left for `draw_thumb` to overwrite and is never background-filled. [channel: side-effect (screen fill)]
- OVERLAP IS NEVER ERASED (anti-flicker): because the covered pixels are not painted to background and then redrawn, a moving thumb shows no flicker in its overlap band; only the newly-exposed track edge is repainted. [channel: side-effect (screen)]
- AXIS ISOLATION VIA `offset`: only the moving-axis pair of `trect` is clipped; the cross-axis pair keeps the thumb's full thickness, so the fill always spans the whole track width/height and one clip fully specifies the sliver. [channel: internal]
- NO-MOVE FAST SKIP: when the new and old leading edges are equal (`beq noerase`) the erase is skipped entirely — a same-value redraw touches no background. [channel: internal]
- SINGLE CONTIGUOUS SLIVER: because a value change translates an equal-size rect, old ∖ new is always ONE contiguous interval, so clipping a single edge (never a two-piece region diff) is exact; the disjoint case degrades to erasing the whole old rect. [channel: internal]
- ERASE-THEN-DRAW ORDER: the background sliver is filled BEFORE `draw_thumb`, so the new indicator is composited last and cannot be clipped by the erase. [channel: side-effect (draw order)]

## IMPROVEMENT
none

## EVIDENCE
Control Manager `defprocs.asm`, scroll-bar defproc: `move_thumb` PROC (EXPORT; dispatched via the defproc jump table entry `DC.W move_thumb  9 New value.`). The min-erase clip is the `ldx <offset` / `lda <rect+y1,x` / `cmp <trect+y1,x` / `beq noerase` / `bcc skip2` block, the down/right branch `cmp <trect+y2,x` / `bcs erase` / `sta <trect+y2,x`, the `skip2` up/left branch `lda <rect+y2,x` / `cmp <trect+y1,x` / `bcc erase` / `sta <trect+y1,x`, and the `erase` label doing `set_patt` (with `PageRgnColor` from the color table) + `_FillRect trect`, followed by `draw_thumb`. `trect` is captured as the old thumb by `new_thumb`'s `lop2` (copies the `Thumb` rect into `trect`) and `offset` is chosen there from `CtlFlag & DIR_SCROLL`; `move_thumb` reloads the new thumb via `CMsetrect2 Thumb+x2`. Field equates `y1=0/x1=2/y2=4/x2=6`, `DIR_SCROLL=$0010`, `THUMB_PART=129`, `PageRgnColor=12`, `minScrollDelay=4*$10` are in the Control Manager `equates.asm`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; every label and field offset source-verified against defprocs.asm / equates.asm.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (scroll-bar defproc, defprocs.asm `move_thumb`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.scrollbar_thumb_proportion` (`new_thumb` — the geometry that produces old `trect` / new `rect`), `prim.system.min_interval_throttle` (the `_WaitUntil` repaint throttle at the top of `move_thumb`), `prim.graphics.pattern_synth` (`set_patt` — the page-track background pattern the sliver is filled with).
