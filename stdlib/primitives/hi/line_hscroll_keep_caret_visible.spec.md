# prim.hi.line_hscroll_keep_caret_visible — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.line_hscroll_keep_caret_visible`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 LineEdit). No Apple code copied.
> ROLE: The LineEdit single-line horizontal auto-scroll — the mechanism that keeps the insertion point on screen when the text is wider than its rectangle. One scalar field, `leHScrollPos` (pixels the text has slid left), is held so that `MeasureText(0..selStart) − leHScrollPos` always lands inside the destRect; the same offset is applied on draw (pen shifts left), on caret/highlight geometry (rects shift left), and INVERTED on mouse hit-test (screen X shifts right into text space). A pointer-drag past either edge nudges the offset in ±10 px steps, clamped so you can never scroll past the end of the text.

## ALGORITHM
Auto-scroll is a redraw-time correction plus a drag-time nudger, both keyed on the single record field `leHScrollPos` and both gated on left-justify (`leJust == 0`; centered/right text never scrolls).

**Redraw-time keep-visible (`CalcHScrollPos` → `CalcNewHScroll`), run at the top of `ReDraw`:**
1. `CalcNewHScroll` guards: if destRect width is 0 (AppleWorks-GS graphics item) return offset 0; if `selStart != selEnd` (a range, not a caret) return "don't care / keep".
2. Measure the insertion point: `X = MeasureThisText(0..selStart)` — the pixel width of the text prefix up to the caret.
3. Compute the caret's inset within the visible box: `insetX = X − leHScrollPos`.
   - `insetX < 0` → caret is off the LEFT edge → out of range.
   - `insetX > destWidth` (where `destWidth = destRect.h2 − destRect.h1`) → caret off the RIGHT edge → out of range.
   - otherwise the caret is already visible → return "keep old offset".
4. Out of range → jump to the shared `@outOfRange` recompute `newHScroll = X − N + 10`, clamped up to `0` if it goes negative — but the subtrahend `N` is NOT the same on both paths (a genuine source quirk; the `@outOfRange` "Y = width of dest rect" comment holds only for the off-RIGHT entry):
   - Off-RIGHT (fell through the `insetX > destWidth` test): `N = destWidth`, so `newHScroll = X − destWidth + 10` and the caret settles 10 px inside the right edge (`insetX == destWidth − 10`).
   - Off-LEFT (took the early `insetX < 0` branch): the code never loaded destWidth, so `N` is still the `leHScrollPos` field-offset EQUATE (`$3A` = 58) left in `Y` from the inset subtract. It computes `newHScroll = max(0, X − 58 + 10) = max(0, X − 48)`, landing the caret at `insetX = min(X, 48)` — NOT a clamp-to-home. Only when `X < 48` does the recompute underflow and clamp to `0` (caret near the left edge).
5. `CalcHScrollPos` inverts the carry sense and de-duplicates: if `CalcNewHScroll` said "keep", or the new value equals the current `leHScrollPos`, report NO-CHANGE; otherwise store the new offset, zero `DispStart` (force a full-line repaint), and report CHANGED.

**Applying the offset (all in `ReDraw` and its helpers):**
- `ReDraw` calls `CalcHScrollPos` first; on CHANGED it calls `EraseDestViewGap`. It positions the pen at the destRect left edge, then `_Move(−leHScrollPos, 0)` slides the whole text left by the scroll amount before drawing from `DispStart` onward (screen = text − scroll).
- `AdjustSelRectH` subtracts `leHScrollPos` from both edges (H1, H2) of a measured SelRect, converting text-space geometry into screen space; `DrawCaret` and `HiLite`/`HiLite2` call it so the caret and highlight land where the scrolled text actually is.
- `EraseDestViewGap` (left-justify only) clears the sliver between the viewRect left edge and the destRect, offsetting the erase rect by `−leHScrollPos` so no stale pixels remain after a scroll.
- `FindPoint2` runs the INVERSE transform for hit-testing: it ADDS `leHScrollPos` to the mouse X (`selPoint+2`) before measuring, mapping a screen coordinate back into text space (text = screen + scroll).

**Drag-time auto-scroll (`LEClick` `@scrollSome`):** while the button is held, `ComputeMaxScrollPos` is computed once (`maxScroll = textWidth − destWidth + 21`, or 0 when the text fits or destWidth is 0). Each drag tick: if the untranslated mouse X is left of the destRect left edge, delta = −10; if right of the viewRect right edge, delta = +10; else no scroll. `newHScroll = leHScrollPos + delta`, clamped to `[0, 10000]` and then down to `MaxScrollPos`. If the clamp leaves the value unchanged it skips the repaint (anti-flicker); otherwise `EraseDestViewGap`, zero `DispStart`, `ReDraw`, reshow caret/highlight, and `_WaitUntil` 4 ticks to pace the repeat.

**Un-scroll on programmatic select:** `LESetSelect` resets `leHScrollPos` to 0 (and redraws + erases the gap) when a new selection is set while scrolled, so an API-driven selection change starts from a home position.

## DATA MODEL
- `leHScrollPos` — WORD field appended to the LE record: the number of pixels the text has been scrolled to the left (0 = text home; larger = later text visible). The single piece of persistent scroll state.
- `leSelStart` / `leSelEnd` — WORD char offsets; auto-scroll tracks the caret only when they are equal.
- `leDestRect` / `leViewRect` — the drawing rect and the clipping/view rect; `destWidth = destRect.h2 − destRect.h1` (`+6` minus `+2`).
- `leJust` — justification; horizontal scroll is active only for left-justify (0).
- `leLength`, `LinePtr` — text length and pointer, fed to `MeasureThisText` for prefix and full-text pixel widths.
- Direct-page scratch: `MaxScrollPos`, `DestWidth` (`ComputeMaxScrollPos` outputs), `DispStart`/`DispEnd` (redraw span; zeroing `DispStart` forces a full repaint), `SelRect` (measured geometry, then screen-adjusted).
- Slop constants: `+10` (keep-visible right margin in `CalcNewHScroll`), `+21` (drag ceiling margin in `ComputeMaxScrollPos`), `±10` (per-tick drag step), `10000` (hard scroll cap).

## INVARIANTS
- CARET INSIDE destRect (the defining property, off-RIGHT path): when `CalcNewHScroll` finds `insetX = MeasureText(0..selStart) − leHScrollPos > destWidth`, the `@outOfRange` recompute `leHScrollPos = X − destWidth + 10` (clamped ≥ 0) settles the caret to `insetX = destWidth − 10`, restoring `0 ≤ insetX ≤ destWidth`. The off-LEFT path (`insetX < 0`) re-enters the SAME `@outOfRange` code but with the wrong subtrahend (`Y` still holds the `leHScrollPos` equate `$3A` = 58, not destWidth), so it yields `insetX = min(X, 48)` — a faithfully-frozen source quirk, NOT a provable in-range bound. [channel: internal (caret state → scroll offset)]
- LEFT-JUSTIFY ONLY: every scroll entry (`CalcHScrollPos`, `EraseDestViewGap`, `LEClick @scrollSome`) is gated on `leJust == 0`; centered and right-justified records never scroll and keep `leHScrollPos == 0`. [channel: internal]
- FORWARD/INVERSE COORDINATE SYMMETRY: draw and caret geometry SUBTRACT `leHScrollPos` (screen = text − scroll: `ReDraw` pen `_Move(−leHScrollPos)`, `AdjustSelRectH`), while mouse hit-test ADDS it back (text = screen + scroll: `FindPoint2`). Both directions must use the identical field, or the caret, the highlight, and click-to-position desynchronize. [channel: internal (coordinate transform) + side-effect (rendered pixels)]
- SCROLL CHANGE ⇒ FULL REPAINT + GAP ERASE: any change to `leHScrollPos` zeroes `DispStart` (so `ReDraw` repaints the entire line, not an incremental span) and triggers `EraseDestViewGap` to clear the left view/dest sliver; both `CalcHScrollPos` and `@scrollSome` do this, and the no-change fast-path skips it to avoid flicker. [channel: side-effect (screen)]
- DRAG AUTO-SCROLL BOUNDED AND THROTTLED: `@scrollSome` steps `leHScrollPos` by ±10 px, clamps to `[0, min(10000, MaxScrollPos)]`, no-ops when the clamp yields no change, and paces with `_WaitUntil` 4 ticks. `MaxScrollPos = max(0, textWidth − destWidth + 21)` is computed once per drag so the caret can never be dragged past the end of the text. [channel: side-effect (screen) + internal (bounds)]
- CARET, NOT RANGE: `CalcNewHScroll` leaves the offset untouched when `selStart != selEnd`; auto-scroll follows a collapsed insertion point only, never a highlighted range. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`le.asm`, LineEdit (labels; source is CR-terminated so line hints are approximate):
- `CalcNewHScroll` (~L3192) — the keep-visible core: destWidth==0 guard, `selStart==selEnd` guard, `MeasureThisText` prefix → `X`, `sbc leHScrollPos` = insetX, `bcc @outOfRange` (off-left, `Y` still = the `#leHScrollPos` equate $3A) and `cmp 1,s`/`bcc @outOfRange` (off-right, `tay` first sets `Y` = destWidth); `@outOfRange` recompute `txa / phy / sbc 1,s / ply / adc #10` — so the subtrahend is destWidth only on the off-right entry — with the `bpl @okay / lda #0` clamp.
- `CalcHScrollPos` (~L3172) — left-justify gate, carry-sense inversion, `cmp [RecPtr],leHScrollPos` de-dup, `stz DispStart` + `sec` (CHANGED) on store; called at the top of `ReDraw`.
- `ReDraw` (~L3037/L3048/L3089) — `jsr CalcHScrollPos`, `bcc @noErase`, then pen `_MoveTo` destRect-left and `_Move (eor #$ffff / inc a) leHScrollPos, 0`; erase-rect right edge also `sbc leHScrollPos` (~L3062).
- `AdjustSelRectH` (~L2900) — `sbc leHScrollPos` from `SelRect+2` and `SelRect+6`; consumed by `DrawCaret` (~L2891) and `HiLite`/`HiLite2` (~L2944).
- `EraseDestViewGap` (~L3129) — left-justify guard, `GetSelRect` on a zeroed Disp span, `_OffsetRect` by `−leHScrollPos`, `_EraseRect`.
- `FindPoint2` (~L2620) — `adc leHScrollPos` into `selPoint+2` before measuring (the inverse transform).
- `ComputeMaxScrollPos` (~L1174) — `destWidth==0 ⇒ 0`; `textWidth ≤ destWidth ⇒ 0`; else `textWidth − destWidth + 21`.
- `LEClick` `@scrollSome` (~L1058) — `ldx #-10`/`ldx #10` per edge, `adc leHScrollPos`, `bpl/lda #0`, `cmp #10000`, `cmp MaxScrollPos` clamp, `beq @noScrollNeeded` anti-flicker, `EraseDestViewGap` + `stz DispStart` + `ReDraw` + `_WaitUntil` 4 ticks; `ComputeMaxScrollPos` called once at ~L1015 before the drag `Wait` loop.
- `LESetSelect` (~L1239) — un-scroll to 0 + redraw when `leHScrollPos != 0`.
- Field origin: header note (~L96) "Added leHScrollPos field to end of LE Record"; Hilite respects it (~L117). All algorithm and invariant claims source-verified against these labels.

## PROVENANCE
GS/OS 6.0.1 LineEdit (`GSToolbox/LineEdit/le.asm`). Apple 1988-92 (the horizontal-scroll work is dated 11-Mar-91 / 14-May-91 / 22-Jan-92 DAL in the source). occ. 1 (NEW; the single-line horizontal auto-scroll that keeps the insertion point visible — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass captured LineEdit's selection/scrap primitives but not the scroll-offset engine). Cross-refs: `prim.hi.sel_range_to_rect` (the `GetSelRect`/`MeasureThisText` prefix-measure producer this consumes), `prim.hi.desk_scrap_clipboard_bridge` and `prim.hi.cdef_wraps_manager_object` (sibling LineEdit primitives).
