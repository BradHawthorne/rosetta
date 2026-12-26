# prim.graphics.qd_region_model — CANONICAL SPEC (the QuickDraw II region = bbox + coalesced inversion-point scanline list)

**CANONICAL PRIMITIVE:** `prim.graphics.qd_region_model`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II rgndefs.equs + region.equs + the iPackRgn output format
> (rgndefs.asm). Owned-redrawn. THE data model the entire QD2 clip/region cluster is built on — the structural
> peer that `region_scanconvert`, `region_boolean_scan`, and `region_clip_walker` all read/write. NET-NEW.
> The same coalesced-scanline-region representation QuickDraw (classic Mac) uses — load-bearing for the ADR-0007
> window/control clip behavior.

## DATA MODEL (the region in memory — owned-redrawn layout)

A region is a variable-length structure in a relocatable handle:

```
offset  field        meaning
  0     RgnSize      word: total byte length of the region (>= 10)
  2     BBoxTop      word \
  4     BBoxLeft     word  | the bounding box (top,left,bottom,right), in the region's coordinate space
  6     BBoxBottom   word  |
  8     BBoxRight    word /
 10..   scanline data: a sequence of groups, each:
            V                word: a scan line at which the inside/outside pattern CHANGES
            H1 H2 ... Hn     words: an EVEN number of X-coordinates = the on/off transition (inversion) points
                             on/after row V (paired: [H1,H2) inside, [H3,H4) inside, ...)
            MaxInt           word: end-of-row marker (no more H on this V)
         ... repeated for each V where the horizontal extent changes ...
         MaxInt              word: end-of-region marker (a second MaxInt after the last row's MaxInt)
```

A **rectangular region** is the degenerate minimum: RgnSize == 10, just the bbox, no scanline data (the bbox IS
the region). Code everywhere fast-paths on `[RgnPtr] == 10` (= "is this region a plain rectangle?"). Non-rect
regions carry the inversion-point rows. The representation is **coalesced + minimal**: only rows where the shape's
horizontal profile changes appear; the inversion points are sorted (V ascending, then H ascending within a row);
runs are merged so no row has redundant points.

## ALGORITHM (how the model is used)

- **Inside test** (a point/scan is "inside" the region): walk down to the row V <= y, then XOR-toggle across that
  row's H values — odd number of crossings to the left of x => inside. This toggle/inversion semantics is why the
  H's are called "inversion points."
- **Empty region**: bbox is (0,0,0,0) and RgnSize == 10 (the canonical empty; SetEmptyRgn writes exactly this).
- **The MaxInt sentinels** terminate a row (single MaxInt) and the whole region (double MaxInt) so a scanner needs
  no length field while walking — it stops on the double sentinel.

## INVARIANTS

- RgnSize >= 10 always; a rectangular region is EXACTLY 10 bytes (bbox only) — this length test is the universal
  rect/non-rect discriminator (`cmp #10`). Breaking it breaks every fast path.
- The bbox is the TIGHT bounding box of the region's inversion points (PackRgn computes it as min/max H over all
  points, top = first point V, bottom = last point V).
- Inversion points per row are EVEN in count (each inside-run contributes an enter and an exit H).
- Rows are V-sorted ascending; H's within a row are H-sorted ascending; the region is coalesced (no empty rows,
  no zero-width runs after Cull).
- Coordinates are signed 16-bit; MaxInt ($7FFF-ish, the QD MaxInt = 32767/2 per CORE.GLOBALS2 but the row/region
  sentinel uses the toolbox MaxInt) is reserved as the sentinel and never a real coordinate.

## EVIDENCE

rgndefs.equs documents BBoxLen/Top/Left/Bottom/Right and the three overlapping ZP variable sets (Put/Map, Pack/
Sort/Cull, RgnOp/Scan). iPackRgn's header spells the output format byte-for-byte ("Rgnsize (minimum 10 bytes) /
RgnBBox / V1 H1..Hn Maxint / ... / Maxint"); its code writes RgnSize, the 4 bbox words, then rows terminated by
MaxInt and a final MaxInt. region.equs S_* state-record offsets confirm the rect (LOffset/LMask/ROffset/RMask/
RgnTop/RgnBot) vs non-rect (RgnPtr/DataPtr/ThisV/NextV) duality. The `cmp #10` rect test recurs in InitRgn,
InitRgnUp, iPackRgn.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II rgndefs.equs/region.equs/rgndefs.asm — QuickDraw II team; Konstantin + Dave (rgndefs,
Feb-Mar 1989). (c) Apple 1985-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only (the model); consumers carry the C structs on demand

The model is a layout spec; a `graphics/qd_region.h` struct + accessors land on demand with the first consumer
(region_scanconvert or region_clip_walker). The rect fast-path (size==10) is the single most important derived
predicate (`Region_IsRect(rgn) := rgn->size == 10`).

---
