# prim.graphics.slope_line_fill — CANONICAL SPEC (DrawLine: fixed-point slope-stepped wide-line as per-scanline slab fill)

**CANONICAL PRIMITIVE:** `prim.graphics.slope_line_fill`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II lines.asm (DrawLine/DrawLine2 + FastRatio). Owned-redrawn. The
> wide-line rasterizer: draws a pen-thick line from (X1,Y1) to (X2,Y2) by stepping fixed-point left/right edges per
> scan line and filling the slab between them — NOT a per-pixel Bresenham. NET-NEW. Consumes rect_clip_intersect,
> span_blit_raster, saveunder_cursor.

## ALGORITHM (language-neutral, owned-redrawn)

1. Order the endpoints top-to-bottom (swap if Y2<Y1; swap X to match). Pure-horizontal/vertical lines are a
   degenerate rect -> drawn by DrawRect and exit (the H/V short-circuit).
2. Expand the line's bounding rect by the pen width/height (a thick line is a parallelogram; the bound is the
   endpoints + pen size). Clip the bound to port∩bounds (BMakeMinRect); exit if null.
3. **Inverted slope**: compute Slope = dh/dv (16.16 fixed) via FastRatio (a fast fixed-point reciprocal-ratio; the
   inverse slope because we step per scan line in Y). LeftEdge/RightEdge are 16.16, fractional part initialized to
   1/2 ($8000) for FREE rounding; RightEdge = LeftEdge + penWidth.
4. **Pen-height slope adjust**: Adjust = penHeight × Slope (a simple shift for pen height 1 or 2, a _FixMul
   otherwise — the Mensch 3/9/89 fast path); the edges are pre-adjusted by ±Slope/2 to center the pen.
5. **Per-scan-line fill**: for Vert = top..bottom, add Slope to LeftEdge and RightEdge, take the integer (high
   word) of each edge as the run [Left,Right), and fill that slab (span_blit_raster) at this scan line. The
   fractional accumulation gives the anti-stair-step stepping; the pen width makes each row a thick slab.

## DATA MODEL

DP (line.equs): Slope, LeftEdge, RightEdge, SlopeTemp, Adjust (all 16.16); Y1/X1/Y2/X2 (the ordered endpoints),
Rect2 (the line bound), LocalPnSize (pen w/h). Uses FastRatio for the slope, _FixMul for the pen-height adjust.
Outputs: pixels via the slab fill.

## INVARIANTS

- Endpoints ordered top-to-bottom before slope calc (the Y-swap); the X swap keeps the pair consistent.
- Pure H/V lines bypass to DrawRect (a thick H/V line IS a rect) — the H/V short-circuit avoids a divide-by-zero
  in the slope.
- LeftEdge/RightEdge fractional init = 1/2 ($8000) gives correct pixel rounding (the integer edge is
  round(fixed)); changing the init shifts the line by a half pixel.
- The slope is the INVERTED slope (dh/dv) because stepping is per-Y; a near-horizontal line has a large dh/dv and
  the wide slab per row covers it (this is why it's slab-fill not point-plot — fast for any angle).
- Pen height 1/2 use shifts (the optimized multiply); larger uses _FixMul (the general path) — both must produce
  identical Adjust for golden parity.

## EVIDENCE

lines.asm DrawLine: CheckPenVis/GrabPenSize; PreDraw; SetUpPortRegions; the Y/X order swaps; pen-size rect
expansion; BMakeMinRect clip; the AnHVLine -> DrawRect short-circuit; LeftEdge/RightEdge = $8000 fractional init +
penWidth; FastRatio for Slope; the penHeight×Slope Adjust with the `cmp #1`/`cmp #2` shift fast-paths vs _FixMul;
the per-scanline edge += Slope fill. Change-log: 3/9/89 Mensch (pen-size multiply fast path), the
short-circuit-pen-vis/portloc note.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II lines.asm — QuickDraw II team; Mensch (pen-mult fast path, 1989). (c) Apple 1985-1989.
occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; asm kernel on demand (FastRatio is the supporting fixed-point reciprocal)

---
