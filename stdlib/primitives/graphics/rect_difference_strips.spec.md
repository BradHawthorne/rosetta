# prim.graphics.rect_difference_strips — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.rect_difference_strips`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit). No Apple code copied.
> ROLE: TextEdit's frame-margin eraser — clears the border (outer-rect MINUS inner-rect) between a TE record's outer BoundsRect and its inner ViewRect **without touching the live text inside the view**, by decomposing the set difference into four axis-aligned erase strips (top + bottom full-width, left + right full-height) driven straight to `_EraseRect`. Before erasing it (a) optionally insets the outer rect by ONE pixel per edge when the record draws its own bounding-box frame (fDrawBounds), so the 1-px frame line survives; (b) clamps the outer right edge to the vertical scroll bar's left edge so scroll-bar chrome is preserved; (c) swaps the port's 32-byte background pattern to the TE record's content color for the duration so the margin fills with the correct backdrop, then restores it. Each strip may route through the record's client FilterProc (doEraseRect / doRectChanged) for app override.

## ALGORITHM
`EraseFrame` runs a scoped, straight-line frame erase (no region math — four rect blits):
1. **SaveBackground** — GetPort, snapshot the port's 32-byte `GrafPort.BkPat`, then flood BkPat with the TE color table's `content` color (via SetupColorPtr) so the subsequent erases paint the record's backdrop, not whatever pattern the port carried.
2. **Inset-enable** — `TempWord = $FFFF` iff `GetTEHighFlags & fDrawBounds` ($0080), else `$0000`. This is the per-edge inset switch.
3. **Seed the two rects** — copy `BoundsRect {top,left,bottom,right}` into BOTH `DrawRect` and `TempRect`. When TempWord is set, inset inward by 1 as each field is copied: the loop splits on `cpx #4` so top/left (offsets 0/2) get `inc a` (+1) and bottom/right (offsets 4/6) get `dec a` (−1) — a symmetric 1-px inset that spares the drawn bounding-box line. `DrawRect` is the STABLE outer reference; `TempRect` is the MUTABLE per-strip scratch.
4. **Scroll-bar right-clamp** — if `GetVertScrollBar` returns a non-nil handle, deref it and set `DrawRect.right = TempRect.right = [scrollbar].ctlRect.left`, so the vertical scroll-bar column is excluded from the erase.
5. **Emit four strips** (each via `EraseTempRect`), differencing the outer `DrawRect` against the inner `ViewRect`:
   - **TOP:** `TempRect.bottom ← ViewRect.top` → full-width band above the view.
   - **BOTTOM:** `TempRect.top ← ViewRect.bottom`, `TempRect.bottom ← DrawRect.bottom` → full-width band below the view.
   - **LEFT:** `TempRect.right ← ViewRect.left`, `TempRect.top ← DrawRect.top` (bottom carried from the BOTTOM strip = `DrawRect.bottom`) → full-height band left of the view.
   - **RIGHT:** `TempRect.left ← ViewRect.right`, `TempRect.right ← DrawRect.right` → full-height band right of the view.
   Horizontals span the full clamped width, verticals span the full height, so the four corners are covered twice — harmless because `_EraseRect` is idempotent; and every strip lies strictly OUTSIDE ViewRect, so the text interior is never erased.
6. **RestoreBackground** — put the saved 32-byte BkPat back (balanced save/restore).

`EraseTempRect`: if the record carries a `FilterProc`, `PassTempRect` then `CallFilterProc(doEraseRect)` — if the filter claims it (returns non-zero) the built-in draw is skipped; otherwise `_EraseRect(TempRect)`. Afterward, if a filter exists, `CallFilterProc(doRectChanged)` notifies it.

## DATA MODEL
- `TERecord.BoundsRect` (outer rect), `TERecord.ViewRect` (inner clip rect) — QuickDraw `Rect {top(0), left(2), bottom(4), right(6)}`.
- `DrawRect`: the stable outer bounds (optionally 1-px inset, right-clamped) — the invariant reference across all four strips.
- `TempRect`: the mutable per-strip scratch — each strip mutates 1–2 edges then draws; unmodified edges carry over from the prior strip by design.
- `TempWord`: `$FFFF`/`$0000` inset-enable, derived from `fDrawBounds` ($0080) in the `TextFlags` high word.
- `VertScrollBar`: control handle in the record; its `ctlRect.left` clamps the erase right edge.
- Port `BkPat` (32 bytes): temporarily flooded with `TEColorTable.content` color, then restored.
- `FilterProc`: optional client callback (verbs `doEraseRect` / `doRectChanged`).

## INVARIANTS
- OUTER-MINUS-INNER, INNER NEVER TOUCHED: all four strips lie strictly outside ViewRect (top-strip bottom = ViewRect.top, bottom-strip top = ViewRect.bottom, left-strip right = ViewRect.left, right-strip left = ViewRect.right), so the live text area inside ViewRect is never erased. [channel: internal (geometry) -> side-effect (only pixels outside the view)]
- FOUR STRIPS, CORNERS DOUBLE-COVERED (IDEMPOTENT): horizontals are full clamped-width and verticals are full height, so each corner is erased twice; correctness relies on `_EraseRect` being idempotent, and any edge where ViewRect coincides with DrawRect yields a degenerate (empty) strip that draws nothing — hence "up to four" non-empty strips. [channel: side-effect (pixels)]
- FRAME-LINE PRESERVED VIA SYMMETRIC 1-PX INSET: when `fDrawBounds` is set the outer rect is inset inward by 1 on every edge (top/left +1, bottom/right −1) BEFORE differencing, so the record's own bounding-box line is excluded from the erased margin. [channel: internal]
- SCROLL-BAR COLUMN EXCLUDED: when a vertical scroll bar exists, the erase right edge is clamped to its `ctlRect.left`, so the scroll-bar chrome survives the frame erase. [channel: side-effect]
- BACKDROP-COLOR SCOPED SWAP: the port's 32-byte background pattern is saved, flooded with the TE `content` color for the erases, and restored — the margin fills with the record's backdrop and no port state leaks past the routine. [channel: side-effect (port state, balanced save/restore)]
- CLIENT-OVERRIDABLE ERASE: each strip is offered to the record's `FilterProc` (`doEraseRect`) before the built-in `_EraseRect` and notified (`doRectChanged`) after, so an app can intercept or observe every strip. [channel: side-effect (callback)]

## IMPROVEMENT
none

## EVIDENCE
`draw.aii` **EraseFrame** (`PROCNAME Export`): the `SaveBackground` … `RestoreBackground` bracket; `jsr GetTEHighFlags` / `and #fDrawBounds` (=$0080, `GlobalEquates`) → `dec TempWord` gives $FFFF; the `BoundsRect` copy `@loop` with `bit TempWord` / `bpl @2` and `cpx #4` / `blt @1` splitting top/left `inc a` from bottom/right `dec a`, storing into BOTH `DrawRect,x` and `TempRect,x`; `jsr GetVertScrollBar` / `beq @noBar` → `DerefTempPtr` → `CtrlRecord.ctlRect.left` clamps `DrawRect.right`/`TempRect.right`; the four `jsr EraseTempRect` calls, each first setting one `TempRect` edge from `ViewRect.{top,bottom,left,right}` and `mov`-carrying a `DrawRect.{bottom,top,right}` edge. `EraseTempRect` PROC: `FilterProc+1` gate → `PassTempRect` / `CallFilterProc` (`doEraseRect`) → `_EraseRect` → `doRectChanged`. `SaveBackground`/`RestoreBackground` (`fastdraw.aii`): copy the 32-byte `GrafPort.BkPat`, flood with `SetupColorPtr`'s `TEColorTable.content` word, restore. `GetVertScrollBar` (`record.aii`): reads `TERecord.VertScrollBar` handle (nil → 0). `GetTEHighFlags` (`record.aii`): reads `TextFlags+2`. Contrast `ClipTempRect` (`draw.aii`), the sibling that clamps a TempRect INTO ViewRect — deliberately NOT called here, confirming the frame erase targets the region OUTSIDE the view. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified.)

## PROVENANCE
GS/OS 6.0.1 TextEdit (GSToolbox/TextEdit, `draw.aii` `EraseFrame`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `ClipTempRect` (the sibling that clips a rect INTO the view instead of erasing the frame around it), `SaveBackground`/`RestoreBackground` (the scoped port-BkPat swap it brackets with), `prim.graphics.scoped_clip_region_bracket` (the general scoped-port-field pattern).
