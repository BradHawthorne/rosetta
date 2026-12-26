# prim.graphics.rect_clip_intersect — CANONICAL SPEC (MakeMinRect: N-way rectangle intersection clamp, null-on-empty)

**CANONICAL PRIMITIVE:** `prim.graphics.rect_clip_intersect`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II clipping.asm (iMakeMinRect / iBMakeMinRect + Y1ToMinRect/
> MinRectToY1). Owned-redrawn. The geometric pre-clip every draw runs: intersect the candidate rect with the
> port/bounds/clip/vis bounding rects, returning the tightest valid draw rect or "null" (carry set). NET-NEW.
> Feeds the blit orchestrator and every shape verb. Distinct from `prim.graphics.rect_algebra` SectRect (that is
> the 2-rect pascal-glue toolcall; THIS is the internal fast 4-way clamp on DP).

## ALGORITHM (language-neutral, owned-redrawn)

Clamp a working rectangle `MinRect` to the intersection of itself with four rects: PortRect, BoundsRect, and the
bounding boxes of two regions (ClipRgn via RgnPtrA, VisRgn via RgnPtrB, pre-dereferenced+locked). For each of the
four edges:
- **Top, Left** (the upper-left corner): take the MAXIMUM across {MinRect, PortRect, BoundsRect, RgnA.bbox,
  RgnB.bbox} — a cascade of `cmp; bpl keep; lda other` selecting the larger.
- **Bottom, Right** (the lower-right corner): take the MINIMUM across the same five — a cascade selecting the
  smaller (`bmi`).

After the four clamps, test validity: if Top >= Bottom OR Left >= Right the intersection is EMPTY -> return carry
SET (null). Else carry CLEAR (a valid rect left in MinRect). The region bboxes are read at fixed offsets
([RgnPtrA],2 = top, +2 walk to left/bottom/right) since a region's first words are its bbox (qd_region_model). The
B-entry (iBMakeMinRect) first copies Y1->MinRect (the line/shape staging rect) then falls through.

## DATA MODEL

DP inputs: MinRect (8 bytes: top,left,bottom,right), PortRect, BoundsRect (the port LocInfo), RgnPtrA/RgnPtrB
(deref'd+locked region pointers — bbox at +2..+8). Output: MinRect clamped in place; carry = null flag. Y1ToMinRect/
MinRectToY1 shuttle the staging rect Y1/X1/Y2/X2 <-> MinRect. Clobbers A/Y. The Y register walks the region bbox
offset (2,4,6,8 by `iny iny`).

## INVARIANTS

- Output carry: SET == null/empty intersection (caller must skip drawing), CLEAR == valid rect. Every draw verb
  branches on this (`bcc Continue / brl NeverMind`).
- The region pointers MUST be pre-dereferenced AND locked (the header states it) — MakeMinRect does not deref;
  passing a raw handle is a fault.
- Region bbox is read at the region's first 4 words (offset +2..+8 from the region pointer) — the qd_region_model
  bbox-first layout is a hard dependency.
- Top/Left use signed `bpl` (>= via max); Bottom/Right use signed `bmi` (<= via min) — coordinates are signed
  16-bit; the asymmetry (max for upper-left, min for lower-right) is the intersection.

## EVIDENCE

clipping.asm iMakeMinRect: the four cascades (TopOk1..4, LeftOk1..4 with `bpl`; BottomOk1..4, RightOk1..4 with
`bmi`) over PortRect/BoundsRect/[RgnPtrA],y/[RgnPtrB],y; then `lda MinRect; cmp MinRect+4; bpl NullRect` and
`lda MinRect+2; cmp MinRect+6; bpl NullRect`; `clc;rtl` valid vs `sec;rtl` null. iBMakeMinRect = `jsr Y1ToMinRect`
fall-through. The header documents the four-rect intersection + the carry semantics + the deref/lock precondition.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II clipping.asm — QuickDraw II team (GS ROM 2.0). (c) Apple 1985-1987. occ. 1. MODE-S; no
Apple code copied.

## IMPL (LAYER 2) — `graphics/rect_clip_intersect.macros.asm` (asm, on demand)

`_MakeMinRect` (and `_BMakeMinRect` Y1-staging variant) over the DP rect contract; the 4-way max/min cascade
parameterized. Header carries the carry-null ABI + the deref/lock precondition. Test: a sweep of candidate rects
vs fixed port/bounds/regions asserting the clamped rect + the null flag.

---
