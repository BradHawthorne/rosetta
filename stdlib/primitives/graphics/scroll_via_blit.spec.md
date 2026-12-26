# prim.graphics.scroll_via_blit — CANONICAL SPEC (ScrollRect: copy the rect by (dh,dv) then erase the difference region)

**CANONICAL PRIMITIVE:** `prim.graphics.scroll_via_blit`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II pixelmaps.asm (ScrollRect). Owned-redrawn. The scroll primitive:
> shift a rect's content by (dh,dv) within the port via an overlapping same-map blit, then compute and erase the
> newly-exposed difference region and hand it back as the update region. NET-NEW. Composes blit_orchestrator +
> region_boolean_scan + region fill.

## ALGORITHM (language-neutral, owned-redrawn)

ScrollRect(theRect, dh, dv, updateRgn):

1. Bring the port LocInfo to DP as BOTH the SrcLocInfo and DestLocInfo (with the PortRect as both Src/DestRect) —
   reusing the orchestrator's port-aliasing.
2. Clip theRect to the port rect (manually, because it must be stored where the PortRect already is).
3. Turn the (clipped) target rect into a Src rect and a Dest rect offset by (dh,dv): for dv>0 the dest top moves
   down by dv and the src bottom moves up by dv (and symmetric for dv<0); same for dh horizontally. This makes the
   blit copy the OVERLAPPING content shifted by the scroll delta.
4. Set XferMode = Copy; build the src/dest clip regions from clipRgn∩visRgn; call StdPixels (blit_orchestrator) —
   which detects the overlap and picks the scroll-safe direction automatically.
5. **Difference region**: compute the region that is in the source region but NOT the dest region (the area that
   scrolled OFF / the newly-exposed strip) via a region difference, ERASE it (fill with the background pattern),
   and return it in updateRgn so the caller knows what to redraw.

## DATA MODEL

Stack params: TheRectPtr, dh, dv (words), updateRgn (handle). DP: the port LocInfo aliased to Src+Dest, SrcRect/
DestRect adjusted by deltas, XferMode=Copy, the clip/vis regions. Uses region_boolean_scan (Diff) + a region erase.

## INVARIANTS

- The src/dest rect offset MUST mirror the scroll delta so the blit copies the surviving content to its new
  position; the bidirectional sign handling (dv>0 vs dv<0, dh>0 vs dh<0) must keep src and dest the same SIZE.
- The blit is intentionally an overlapping same-map copy -> the orchestrator's overlap-direction detection is
  load-bearing (scroll without it tears).
- The difference region = src_region MINUS dest_region (the exposed strip); erasing it with the background pattern
  + returning it as updateRgn is the QD scroll contract (apps redraw the update region).
- Clipping is to the PortRect (content scrolls within the port, not beyond).

## EVIDENCE

pixelmaps.asm ScrollRect: the in-source flow comment (steps 1-6 listed verbatim, incl. "create a region that is
the difference of the src and dest regions and erase it"); brings PortLocInfo to Src+Dest; the manual target-rect
clip to PortRect; the dV/dH MoveUp/MoveLeft sign-handling adjusting Src/DestRect; XferMode Copy; the difference-
region erase. The "Warning to all who follow" notes the DestLocInfo/PortLocInfo aliasing dependency.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II pixelmaps.asm — QuickDraw II team. (c) Apple 1985-1987. occ. 1. MODE-S; no Apple code
copied.

## IMPL (LAYER 2) — spec-only; cciigs-C on demand (composes the orchestrator + region diff)

---
