# prim.graphics.blit_orchestrator — CANONICAL SPEC (StdPixels/RgnBlt/CopyPixels: clip + stretch + overlap-direction + slice-route)

**CANONICAL PRIMITIVE:** `prim.graphics.blit_orchestrator`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II pixelmaps.asm (iStdPixels/iRgnBlt/iSharedMRSetup/SandDEqual/
> iShareShieldStuff/PPToPort). Owned-redrawn. The pixel-map-to-pixel-map transfer MANAGER that sets up and routes
> to the `shifted_slice_blit` kernels — the engine behind CopyPixels/PaintPixels and the inner driver of
> ScrollRect/icon/image blits. NET-NEW. Consumes rect_clip_intersect, region_clip_walker, shifted_slice_blit,
> saveunder_cursor (shield), locinfo_pixelmap.

## ALGORITHM (language-neutral, owned-redrawn)

CopyPixels(SrcLocInfo, DestLocInfo, SrcRect, DestRect/Point, Mode, [MaskRgn]) is realized as:

1. **Chunkiness check**: source and dest pixel maps must be the same color depth (SCB bit 7 — 320 vs 640); if not,
   error NotEqualChunkiness ($-2... a defined QD error). (Stretching/depth-convert is NOT supported across modes.)
2. **Picture capture**: if the dest IS the current port AND a picture is being recorded, emit a picture op instead
   of drawing (PutPictStuff) and return.
3. **Clip source rect to source bounds**, adjusting the dest point by however much the upper-left was clipped (so
   the visible source region maps to the right dest pixels). Invalidate if Top>=Bottom or Left>=Right.
4. **Stretch dest point into a dest rect** of the same size as the clipped source (CopyPixels preserves size; the
   ScalePt/stretch variant scales — Nov-18-86 added stretching).
5. **MakeMinRect** the dest rect against port/bounds/clip/vis (SharedMRSetup -> rect_clip_intersect); if the dest
   got clipped, ADJUST the source rect by the same deltas (so src and dest stay registered).
6. **Overlap-direction detection** (SandDEqual + the global-coordinate compare): if src and dest are the SAME pixel
   map and the rects overlap, decide forward/backward in BOTH axes (VertBackward/HorBackward) so the copy doesn't
   clobber not-yet-read source pixels — the scroll-safe direction. Computed by comparing src/dest top (then left)
   in global coordinates.
7. **Shield the cursor** over the affected rect (ShieldCursor — saveunder_cursor), set up the 3 clip regions
   (Clip∩Vis∩Mask via region_clip_walker), then route to the correct slice kernel: {F|B} × {Copy|Or|XOR|BIC} ×
   {fast|masked} per direction + mode + clip-shape, looping over scan lines.

PPToPort (PaintPixels) is the toolbox-call wrapper: read the source LocInfo + rect + dest point + mode from the
stack to DP, take the dest LocInfo from the current port, fake a WideOpen mask region, set ClipToPortToo, call the
core, then reset the port dirty flags and return errors via BusyErr.

## DATA MODEL

DP slice/slab contract + SrcLocInfo/DestLocInfo (locinfo_pixelmap), SrcRect/DestRect/DestPoint, XFerMode,
RgnHandleA/B/C (Clip/Vis/Mask), VertBackward/HorBackward (direction flags), ClipToPortToo. DestLocInfo deliberately
OVERLAYS the PortLocInfo on DP (so MakeMinRect can clip to the port's bounds/clip/vis using the same machinery — a
documented memory-aliasing trick). Errors via BusyErr/the error data.

## INVARIANTS

- Same chunkiness required (src.SCB.bit7 == dest.SCB.bit7); cross-depth blit errors (NotEqualChunkiness).
- DestLocInfo aliases PortLocInfo on DP — the routine relies on this to reuse MakeMinRect (the in-source warning
  "StdPixels takes advantage of the fact that the DestLocInfo lives on the same part of zeropage as PortLocInfo").
- Source-rect clip adjusts the dest point; dest-rect clip adjusts the source rect — the two stay pixel-registered
  (any asymmetry shifts the image).
- Overlap direction: same-map overlapping copies MUST pick backward when dest is below/right of source — else the
  copy reads already-overwritten source (the scroll-tear bug). Direction is per-axis (V and H independent).
- Cursor is shielded over the min-rect BEFORE drawing and the dirty flags reset AFTER (PPToPort).
- Off-screen dest is allowed (DestRef may be RAM, not the screen) — the blit is framebuffer-agnostic.

## EVIDENCE

pixelmaps.asm iStdPixels: IsDestPort -> PutPictStuff; CheckPenVis; jml RgnBlt. iRgnBlt: SCB chunkiness EOR test ->
NotEqualChunkiness; the source-rect-to-bounds clip with DestPoint adjust; the dest-point->dest-rect stretch loop;
`jsl SharedMRSetup` (MakeMinRect); the dest-clip->src-rect re-adjust loop; SandDEqual + the global-coord forward/
backward compare setting VertBackward/HorBackward; ShieldCursor; the slice routing. PPToPort: reads SrcLocInfo/
SrcRect/DestPoint/Mode from stack, PortLoc2ZP for dest, WideOpen mask, ClipToPortToo, CallPP, DirtyPort, BusyErr.
Change-log: Jun-86 (bank-boundary crossing), Aug-8-86 (bank-reg-on-stack crash fix), Nov-18-86 (stretching),
Mar-11-87 (pen-not-visible no longer errors), 12/1/87 GCP (seek direction).

## PROVENANCE

GS/OS 6.0.1 QuickDraw II pixelmaps.asm — QuickDraw II team; GCP=GC Patton (seek direction). (c) Apple 1985-1987.
occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; cciigs-C orchestrator on demand

`graphics/blit_orchestrator.c` driving the asm slice kernels + region_clip_walker + rect_clip_intersect.
spec-only first.

---
