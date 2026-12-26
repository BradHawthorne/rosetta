# prim.graphics.region_scanconvert — CANONICAL SPEC (shape -> region: accumulate inversion points, cull, quicksort, pack)

**CANONICAL PRIMITIVE:** `prim.graphics.region_scanconvert`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II rgndefs.asm (OpenRgn/CloseRgn, iPutRect/iPutLine/iPutRgn,
> iCullPoints, iSortPoints, iPackRgn). Owned-redrawn. The shape->region scan-converter: turns drawing ops
> performed between OpenRgn/CloseRgn (or a rect/oval) into the coalesced `prim.graphics.qd_region_model`.
> NET-NEW. The producer of regions; the dual of `region_clip_walker` (the consumer).

## ALGORITHM (language-neutral, owned-redrawn)

Region construction is a four-stage pipeline that converts an arbitrary outline into the minimal coalesced region:

1. **ACCUMULATE inversion points** (PutRect / PutLine / PutRgn into a growable buffer `BufHandle`):
   - **PutRect**: a rectangle contributes its four corners as inversion points — (Top,Left),(Top,Right),
     (Bottom,Left),(Bottom,Right) — encoding "from Top to Bottom, the run [Left,Right) is inside."
   - **PutLine**: a polygon EDGE contributes one inversion point per scan line it crosses, at the X where the edge
     sits on that Y. Vertical edges are ignored (they connect, contributing nothing). Bytes needed are
     `8 * (min(|dh|,|dv|)+1)`; the edge is walked adding `slope/2` per row (the Bresenham-of-region step) emitting
     a point per crossed scan line.
   - **PutRgn**: an existing region's bbox contributes 4 corner points (used by region-vs-region ops shortcuts).
   - Each point is a (V,H) pair; the buffer grows on demand (it is a handle; the allocator extends it).
2. **CULL** (CullPoints): adjacent duplicate / collinear points that cancel are removed — two inversion points at
   the same (V,H) annihilate (an enter+exit at one spot is a no-op); the last two points get special cull
   treatment. This keeps the buffer minimal before sorting.
3. **SORT** (SortPoints): the inversion points are QUICKSORTED by (V then H) — an in-place median-ish quicksort
   (iptr/jptr partition around a Mid (V,H); swap out-of-order pairs; recurse on partitions; a small-partition
   cutoff). After sort the points are in scan order.
4. **PACK** (PackRgn): walk the sorted points, emitting the qd_region_model: write min RgnSize=10 + bbox (top =
   first point V, bottom = last point V, left = min H, right = max H over all points); then for each distinct V
   start a new row (write V), emit the row's H values, terminate with MaxInt; double-MaxInt at the end; resize the
   handle to the exact final length (TidyUp). PtCount==4 is the rectangle fast case (emit bbox, size 10).

## DATA MODEL

ZP (rgndefs.equs, three overlapping sets): the Put/Map set (Index, Slope, Horiz, V, H, DeltaX/Y) for accumulate;
the Pack/Sort/Cull set (iptr, jptr, MinH, MaxH, CurY, lptr, rptr, MidV, MidH, SpCount, Sluff, NextY, DestY,
PointV, PointH); `BufHandle`/`BufPtr`/`PtCount` thread all stages. The output region handle = RgnHandleA/RgnPtrA.
OpenRgn sets a "recording" flag (NoRgnRecord cleared in DirtyDPFlags) so subsequent draw verbs route to Put*
instead of pixels; CloseRgn runs cull->sort->pack and clears recording.

## INVARIANTS

- OpenRgn-while-already-open returns error $0430 (the documented dup-open code; harvested from the 3/29/89 mensch
  note). Recording is a single global flag; nested OpenRgn is illegal.
- PutLine ignores vertical edges (they self-connect) — only edges with dv != 0 emit points.
- The byte estimate `8*(min(|dh|,|dv|)+1)` MUST pre-grow the buffer (PutLine's SEG 20-May-86 error-return guards
  the allocation).
- Pack's PtCount==4 => emit the bbox as a size-10 rectangular region (the rect fast path is produced here, read
  everywhere by qd_region_model's size==10 test).
- The 65816 `cmp` signed-compare caveat: square/coordinate compares in Pack use UNSIGNED branches where the values
  are known non-negative (the in-source warning) — a portability fence.
- Sort is by (V,H) lexicographic; ties keep enter-before-exit ordering so Pack's run pairing is correct.

## EVIDENCE

rgndefs.asm: iPutRect inserts 4 bbox corners; iPutLine computes `8*(Min(abs(dh),abs(dv))+1)` bytes, walks
`Horiz := Horiz + Slope/2` per row emitting slabs/points; iCullPoints deletes the last two points conditionally;
iSortPoints is a partition quicksort (lptr/rptr/MidV/MidH, "If Iptr <= Jptr bump both… swap them"); iPackRgn
(header format quoted) writes size+bbox+rows+double-MaxInt, special-cases PtCount<=4, resizes via ResizeHandle.
OpenRgn error $0430; PutLine SEG error addition.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II rgndefs.asm — QuickDraw II team; Konstantin + Dave (Feb-Mar 1989), SEG=Steve Glass
(PutLine error, May 1986), mensch (OpenRgn, Mar 1989). (c) Apple 1985-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; cciigs-C pipeline on demand

A `graphics/region_scanconvert.c` (cciigs) implementing accumulate/cull/sort/pack against `qd_region.h`; the
quicksort + pack are the load-bearing parts. spec-only first.

---
