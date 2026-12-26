# prim.graphics.region_clip_walker — CANONICAL SPEC (region -> per-scan-line clip mask: Init + Seek, rect fast path vs non-rect state walk)

**CANONICAL PRIMITIVE:** `prim.graphics.region_clip_walker`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II regions.asm (iInitRgn/InitRgnUp, iSeek{1,2,3}Region(s),
> iInit{1,2,3}Region(s), InitUp3Rgns, SetUpScanPtrs, the S_* state record in region.equs). Owned-redrawn. The
> region CONSUMER for drawing: converts a region into a per-scan-line word clip-mask (the ScanMaskRef buffer) that
> `span_blit_raster`/`shifted_slice_blit` consume. NET-NEW. The dual of `region_scanconvert` (the producer).

## ALGORITHM (language-neutral, owned-redrawn)

When QuickDraw fills/blits clipped to a region (the ClipRgn ∩ VisRgn ∩ MaskRgn), it does NOT test point-in-region
per pixel. Instead it builds, per scan line, a WORD clip-mask buffer (1 bit per pixel, set where inside) and ANDs
it into the slab/slice. The walker is a two-call state machine PER REGION:

1. **Init** (iInitRgn / InitRgnUp): set up a per-region STATE RECORD and decide rect vs non-rect by `[RgnPtr]==10`:
   - **Rectangular** (the fast path, flag $8000 in state[0]): precompute the left word offset + left edge mask
     (S_LOffset/S_LMask) and right word offset + right mask (S_ROffset/S_RMask) ONCE from the bbox, plus S_RgnTop/
     S_RgnBot. Every scan line in [Top,Bot) yields the SAME mask (a constant rectangular clip) — no per-line scan.
   - **Non-rectangular** (flag 0): store RgnPtr, DataPtr (into the inversion rows), ThisV=-MaxInt, NextV=bbox top,
     MinX/MaxX/LeftH, and a search direction (S_SeekDir down or up). The scan buffer + size go in S_ScanBuf/
     S_ScanSize.
2. **Seek** (iSeekNRegion(s)): advance the state to a target scan line Y. For rect, mask is constant (inside
   [Top,Bot)) — Seek just gates by S_RgnTop/S_RgnBot. For non-rect, when Y crosses NextV, the next inversion row is
   consumed and the per-line mask is rebuilt: zero the scan buffer, then for each inside-run [H1,H2) on this row,
   set the corresponding bits (via the edge-mask machinery) — the row's H pairs toggle the mask spans. ThisV/NextV
   advance; SeekDir lets the same machinery walk UP (for backward blits / scroll).
3. **Multi-region** (Init2/Seek2, Init3/Seek3): up to THREE regions are walked simultaneously (Clip, Vis, Mask) —
   each with its own state record (the A/B/C sets in region.equs); the three per-line masks are AND-combined into
   the single ScanMaskRef the kernels read. InitUp3Rgns starts all three for an upward walk.

## DATA MODEL

State record (region.equs S_* offsets): rect form {S_GenLInfo, S_LOffset, S_LMask, S_ROffset, S_RMask, S_ScanBuf,
S_ScanSize, S_RgnTop, S_RgnBot}; non-rect form {S_GenLInfo, S_RgnPtr, S_DataPtr, S_ScanBuf, S_ScanSize, S_ThisV,
S_NextV, S_MinX, S_MaxX, S_LeftH, S_currVpos, S_DataIndex, S_SeekDir}; StateRecSize total. Three parallel sets
(RgnHandleA/RgnPtrA/StatePtrA/ScanPtrA … C). `ScanMaskRef` (the combined per-line mask the draw kernels read);
`MaxWidth` = the scan buffer width. `NonRectRegions` flag (set if any of the 3 is non-rect — gates the fast slab).

## INVARIANTS

- `[RgnPtr]==10` selects the rectangular fast path (constant mask, no per-line scan) — the size==10 discriminator
  of qd_region_model, consumed here. Mis-detecting it makes a rect clip pay the non-rect per-line cost.
- The combined ScanMaskRef = AND of all active region masks; a draw is clipped to the INTERSECTION of Clip∩Vis∩
  Mask. An all-$FFFF mask on a line means "no clip this line" and triggers the kernels' FastWay.
- Seek is monotone in the walk direction (S_SeekDir): down for forward blits, up (InitUp/InitRgnUp) for backward/
  scroll — the walker and the slice direction must agree (set by the orchestrator).
- ThisV/NextV bracket the current row's validity; the mask is only rebuilt when Y crosses NextV (rows are sparse —
  most scan lines reuse the prior mask), which is why coalesced regions are cheap to clip against.
- The scan buffer must be sized for the widest possible run (CalcClipSize in init.asm sizes it from the port);
  the walker assumes ScanPtr/MaxWidth are pre-allocated (SetUpScanPtrs / iSetUpPortRegions).

## EVIDENCE

regions.asm: iInitRgn does `lda [RgnPtr]; cmp #10; beq ItsRectangular`; the rect branch sets $8000 + S_LOffset/
S_LMask/S_ROffset/S_RMask/S_RgnTop/S_RgnBot; the non-rect branch sets flag 0 + S_SeekDir + S_RgnPtr + InitDataPtr +
ThisV=-MaxInt + NextV=bbox-top + MinX/MaxX/LeftH. InitRgnUp tests rect (`bne NotRectang`) and reuses iInitRgn for
rect. iSetUpPortRegions/ClipToRgnA/VisToRgnB bring the port's clip+vis to the A/B sets; iInit3Regions/iSeek3Regions
walk three; InitUp3Rgns the upward variant. region.equs gives both S_* layouts + the A/B/C parallel sets +
NonRectRegions flag.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II regions.asm/region.equs — QuickDraw II team; GCP (RgnBlt seek direction, 12/1/87);
Konstantin + Dave. (c) Apple 1985-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; cciigs/asm hybrid on demand

The rect fast path is trivial C; the non-rect per-line mask rebuild is the asm-worthy inner kernel (edge-mask span
set). `graphics/region_clip_walker.{c,macros.asm}` on demand. spec-only first.

---
