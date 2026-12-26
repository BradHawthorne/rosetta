# prim.hi.floating_windoid — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.floating_windoid`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.hi.floating_windoid`  {level: hi-behavior, form: spec-only}  DOMAIN: hi/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Render a borderless, always-on-top floating palette ("windoid") that the
Window Manager does NOT own as a real window — so it floats above all app windows without the WM's layering.
Technique: (1) open a bare GrafPort (not a window) at the palette's screen rect; (2) carve the palette's region
OUT of the system Desktop region (`Desktop FromDesk`) so the WM/desktop won't paint there; (3) OWN the port's
visRgn explicitly (intersect the palette region with the desktop, `SetVisHandle`) — drawing is clipped by hand,
not by a window record; (4) create a dummy real window (`NewWindow`+`SetSysWindow`) ONLY as a handle for the WM
cleanup calls (GetStructRgn/SetWFrame/BringToFront) when forcing a redraw; (5) DRAG by computing the delta
(`DragRect`), `PaintPixels`-moving the palette's pixels to the new spot, recomputing the carved region, and
re-clipping; (6) ZOOM by adding/removing a keypad sub-region to the carved region; (7) on teardown, add the
region BACK to the desktop (`Desktop ToDesk`) + force a WM clean (UpdateDesktop) + dispose the dummy window.

**DATA MODEL.** A bare `GrafPort` ($AA bytes), a `globalPortRect`, a self-owned `windoidRgn`/`visRgn`, a
`deskRgn` (the system desktop region), a dummy `myWinPtr` window (cleanup handle), `tempRgn`/`oldRgn` scratch.
`_Desktop` selectors: GetDesktop / FromDesk (subtract) / ToDesk (add). `kpDelta` = the zoom width delta.

**INVARIANTS.**
- The palette is NOT a WM window — its region is carved from the Desktop (FromDesk at create/move/zoom) and
  restored (ToDesk at destroy); the WM never manages its layer, so it floats above everything.
- The port's visRgn is owned by hand (SetVisHandle); all drawing is hand-clipped to the carved region.
- A dummy real window is kept ONLY to drive WM cleanup (GetStructRgn → bashed-rgn swap → BringToFront/ShowHide)
  when another window's update needs to clean the area the windoid bashed.
- Drag moves pixels with PaintPixels + recomputes the region; it must clip the moved region to the desktop
  (off-screen parts dropped) and convert between global/local coords via OffsetRgn by the port origin.
- On 640→320 mode change the region may be too wide — clip it before adding back (BRC# 75111).

**EVIDENCE.** `Window.a` `CreateWindoid` (OpenPort, NewWindow+SetSysWindow dummy, Desktop GetDesktop/FromDesk,
RectRgn/SectRgn/CopyRgn windoidRgn, OffsetRgn to global, SetPort), `DestroyWindoid` (320-mode clip, Desktop
ToDesk, UpdateDesktop, dispose dummy), `DragWindoid` (DragRect, PaintPixels self-move, region recompute,
FromDesk new rgn, SetVisHandle), `ZoomWindoid` (keypad sub-region add/remove via FromDesk/UnionRgn), `UpdateDesktop`
(GetStructRgn bashed-rgn swap + SetWFrame fVis + BringToFront + ShowHide on the dummy window).

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Window.a` `CreateWindoid`/`DestroyWindoid`/`DragWindoid`/
`ZoomWindoid`/`UpdateDesktop` — Don J. Brady, Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
