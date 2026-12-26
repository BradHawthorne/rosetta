# prim.graphics.cursor_tracking_viewport -- CANONICAL SPEC (focus-following magnified viewport with overlap hysteresis)

**CANONICAL PRIMITIVE:** `prim.graphics.cursor_tracking_viewport`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S source-input distillation of CloseView GS (Don J. Brady 1989-91). Owned-redrawn.
> A magnified viewport (BigRect = the source rectangle currently shown enlarged) FOLLOWS a focus point (the cursor,
> or a detected text-insertion bar) but only RE-CENTERS when the focus drifts past an inner OVERLAP margin -- a
> dead-zone hysteresis that stops the view from jittering on every pixel of mouse motion -- then CLIPS the
> viewport to the screen edges so the magnified window never runs off the display.

## ALGORITHM (language-neutral, owned-redrawn)

1. SIZE the viewport from the power: MaxPt = (screenH/P, screenW/P) = how much source fits in the magnified screen;
   MinPt = MaxPt/2 (the half-size); Overlap (the slop/dead-zone) = MaxPt/5 per axis (NewPower computes these).
2. BUILD a CursorRect around the current focus (cursor hotspot-adjusted, or the insertion-bar rect), clipped to the
   screen, and its center CenterPt.
3. FIRST-PLACEMENT (InitBigRect): center BigRect on CenterPt clamped so it does not overflow top/bottom/left/right
   (if it would, snap to the edge instead).
4. TRACK (SetBigRect): if the CursorRect has moved OUTSIDE the current BigRect on an edge, shift BigRect by just
   enough that the focus re-enters, but only past the OVERLAP margin (the hysteresis) -- if the drift is within
   the overlap, do NOT move (no jitter). Mark the screen dirty + SCBs dirty only when BigRect actually changes.
5. EDGE-CLAMP every move so BigRect stays within [0, screen). Horizontal positions are byte-aligned (AlignPixel)
   to the mode's pixels-per-byte so the magnified copy starts on a byte boundary.
6. STATE-SWITCH (cursor-tracking <-> insertion-bar-tracking): when the input focus kind changes, force a re-center
   + an SCB update.

## DATA MODEL

- BigRect: the current source region shown magnified. LastBigRect: the previous (for erase/dirty compare).
- CursorRect/CenterPt: the focus rect + its center. MaxPt/MinPt: the viewport size + half-size. Overlap: the
   dead-zone margins (top/bottom/left/right).
- power P, mode (for byte alignment).

## INVARIANTS

- I1: BigRect is re-centered ONLY when the focus drifts past the Overlap margin (hysteresis; no per-pixel move).
   (oracle: output)
- I2: BigRect is ALWAYS within [0, screen) after clamping. (oracle: output)
- I3: horizontal edges are byte-aligned to the mode (2 or 4 px/byte). (oracle: output)
- I4 (bug-fix-encoded, BRC#68609): auto-centering must NOT overflow the screen -- the clamp covers the over-center
   case. (oracle: output)
- I5 (bug-fix-encoded, BRC#65723): at 12x a too-wide cursor rect is clamped to a max width so the view does not
   oscillate. (oracle: output)
- I6: dirty flags are set only on an actual BigRect change (no spurious redraws). (oracle: side-effect)

## EVIDENCE

NewPower (MaxPt/MinPt = screen/P, /2; Overlap = MaxPt/5 via _UDivide). InitBigRect (first center + edge snaps).
SetBigRect (the overlap-margin hysteresis moves checkX/minusX/plusX with the Overlap.left/right compares).
SetFrameRect (focus build + clip + the 12x width clamp + the tracking-state switch). BRC#68609/65723 in ReleaseNotes.
owned-redrawn, MODE-S.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Core.aii (Don J. Brady 1989-91). (C) Apple 1989-1992. occ. 1. MODE-S; owned-redrawn.
