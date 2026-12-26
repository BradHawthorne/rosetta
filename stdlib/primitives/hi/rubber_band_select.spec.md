# prim.hi.rubber_band_select - CANONICAL SPEC (HI-leg, 2-D marquee multi-select)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Behavior re-stated in our own words.

## ROLE
Let the user select multiple free-positioned objects by dragging a marquee ('rubber band') rectangle, with LIVE feedback (objects select/deselect as the band sweeps over them, the System-7 'active selection' feel), and the shift-modifier add-to-selection convention.

## ALGORITHM (language-neutral)
  1. On a content mouse-down NOT on an object: anchor the band rect at the click point (y1=y2=clickY, x1=x2=clickX).
  2. Track the drag via the system's drag-rect tracker, passing a CUSTOM ACTION PROC and a drag pattern + limit/slop bounds. The tracker calls the action proc each mouse-tick with the current band rect.
  3. The action proc (running in the tracker's context) walks the object list and, for each object: test rect-intersection with the band; if inside and not-yet-selected -> select+redraw; if outside and was-band-selected -> deselect+redraw. A per-object VISITED bit prevents re-toggling the same object multiple times within one drag.
  4. On release: if the band selected nothing AND we are in a directory window (not the desktop), fall through to selecting the window's source icon (a click in empty window space = select the folder it represents).
  5. SHIFT held = additive (don't first deselect the existing selection); no-shift = the band replaces the selection.

## INVARIANTS
1. The action proc runs in the TRACKER's stack/context - it must save/restore any state it touches and not assume the shell's DP frame. [channel: side-effect (context discipline)]
2. The VISITED bit must be cleared for all objects BEFORE the drag and is the per-drag idempotency guard - without it a slow drag re-toggles. [channel: state-diff (each object toggled at most per-crossing)]
3. Selection is a pure function of (band rect, shift-state, prior selection); the same drag reproduces the same selection. [channel: output]
4. Live redraw during the drag must be clip-safe (only the changed objects redraw) - no full-window repaint per tick. [channel: unchecked - perf/visual]

## EVIDENCE
icons.aii: skip600 anchors dRect at yrat/xrat; pushes #activeDragRect as the action proc + DragPatt + screen2 limit/slop + $0124 (1px grid, return-rect, rubber-band mode) to _DragRect; then walkOfLife with ckRects to finalize; iconSelected flag; the 'select the window's source icon' fallback via windIc; clearAllVisited (ICVISITED clear); comment '20-Jan-93 JCM - Active selection - whooo! :-) ... much like Macintosh System 7 Finder'.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
