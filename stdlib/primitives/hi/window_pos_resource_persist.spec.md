# prim.hi.window_pos_resource_persist — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.window_pos_resource_persist`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Remember a window's on-screen position across opens, SEPARATELY per screen resolution, in a NAMED (or fixed-ID) resource -- restore on open, save-if-moved on close.

## ALGORITHM
The store is an rTwoRects resource = TWO 8-byte rects, [0]=320-mode, [1]=640-mode; the active one is selected by +8 (Bump3by8for640: GetMasterSCB bit7 -> add 8 to the deref'd pointer). RESTORE (on open): LoadResource the rTwoRects (by fixed ID=1 for the host's own window, or by NAME via RMFindNamedResource(plug-in name) for a plug-in window), lock it, pick the 320/640 sub-rect; for the host window BlockMove that rect into the NewWindow2 template's wPosition field (+$3E); for a plug-in window OffsetRect the (already-centered) content rect to the saved global top-left. SAVE (on close): compute the window's current GLOBAL top-left (LocalToGlobal of (0,0) in the window port), compare to the stored rect's origin; if changed, write it back + MarkResourceChange. If a plug-in has NO rTwoRects yet: NewHandle 16 bytes, zero both rects, store the current pos in the active sub-rect, AddResource with a UniqueResourceID($0077xxxx), and RMSetResourceName to the plug-in's name (so it is found by name next time). All resource work is in the HOST's fork at depth 1.

## DATA MODEL
rTwoRects = {rect320[8], rect640[8]} (16 bytes); active sub-rect by Bump3by8for640. Host window: rTwoRects(1) (fixed ID) crammed into rWindParam wPosition (+$3E). Plug-in window: rTwoRects keyed by NAME (RMFindNamedResource / RMSetResourceName), resource ID class $0077xxxx (UniqueResourceID). Save = LocalToGlobal((0,0)) compared to stored origin; MarkResourceChange on diff.

## INVARIANTS
- PER-RESOLUTION: 320 and 640 positions are stored INDEPENDENTLY (the +8 selector) so moving the window in one mode does not disturb the other. [channel: record-layout]
- NAME-KEYED FOR PLUG-INS, ID-KEYED FOR SELF: a plug-in's position survives list reordering because it is keyed by NAME not index; the host's own window uses fixed ID=1. [channel: record-layout]
- SAVE ONLY IF MOVED: the write + MarkResourceChange happen only when the new global origin differs from the stored one (no needless dirtying). [channel: side-effect]
- CREATE-ON-FIRST-SAVE: a missing plug-in rTwoRects is minted (NewHandle + AddResource + UniqueResourceID + RMSetResourceName), never treated as an error. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
CtlPanel.aii SetUpMainWindowLocation (LoadResource rTwoRects(1); Bump3by8for640; BlockMove into rWindParam +$3e wPosition), RecordMainWindPosition (LocalToGlobal; compare; OffsetRect; MarkResourceChange), GetCDevRectangle (RMLoadNamedResource rTwoRects by name -> OffsetRect content rect), SaveWindowLocation (RMFindNamedResource by cdev name; create path: NewHandle 16, UniqueResourceID $0077, AddResource, RMSetResourceName). rez rTwoRects(1) {320 rect, 640 rect}.

## PROVENANCE
David A. Lyons (4-Sep-91 SetUpMainWindowLocation; rTwoRects(1) added per the rez history). occ. 2 (in-file: the host window by ID + the per-plug-in windows by name).
