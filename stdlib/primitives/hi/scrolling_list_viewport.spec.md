# prim.hi.scrolling_list_viewport - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/

OWNED - NO APPLE CODE COPIED. Behavior SPEC re-stated in our own words.

## ALGORITHM (language-neutral)
The scrolling-list machine: present a WINDOWED VIEW of an N-element backing collection inside a fixed rect, with a companion scroll bar whose VALUE is the index of the first visible element. It is the canonical 'show K of N items, scroll to move the window' primitive. Three counts define the window: DataSize = total members, ViewSize = how many fit at once (computed at create-time = floor(rectHeight / memberHeight) unless the caller pre-set it), DisplayTop (= the control VALUE) = the index of the first visible member.

Draw a frame (draw1Member with parameter=0 = whole control, else a single member):
1. If the control is invisible (CtlFlag bit7), do nothing.
2. getmemptr(DisplayTop) -> the first visible member; iterate min(ViewSize, DataSize) members, advancing crect.y1/y2 by memberHeight per row (the cell rect).
3. PER-MEMBER CLIP-CULL (the throughput invariant, 25-Nov-90 DAL): fetch the owner GrafPort's clipRgn bounding box; if the cell rect is entirely above the region top or below the region bottom, SKIP the per-member draw entirely (do not call the member-draw proc). Only cells intersecting the clip are painted.
4. For each surviving cell, invoke prim.hi.list_member_draw (custom CtlMemDraw proc via long_call, else the default draw).
5. If parameter selected a SINGLE member, draw only that one (used by SelectMember/ck_deselected to repaint just-changed cells, avoiding full-list flicker).

Scroll coupling (the list owns a companion scroll bar = CtlListBar):
- setNewValue(newTop): _SetCtlValue(newTop-1) on the SCROLL BAR (the scroll bar's value range is 0-based, the list 1-based), then the list re-clamps DisplayTop and redraws.
- list_action (the CDEF action message #8) receives a scroll-bar PART code (thumb/pageUp/pageDown/lineUp/lineDown) and dispatches via the part_act jump table to translate the part into a DisplayTop delta (+/-1 for arrows, +/-ViewSize for pages, absolute for thumb), clamped to [1 .. DataSize-ViewSize+1].
- ListStart is forced to ((ListSize-ListView)+1) or less (06-05-87 Dan) so the window never scrolls past the end.
- SelectMember2 = select-and-scroll-into-view: if the target index is above the visible top -> set value to it; if below the bottom -> set value to (target - ViewSize + 1) (or +1 if just below, the 'cheat' down_one). An already-visible target does NOT rescroll (Owen Rubin 21-Nov-88).

## DATA MODEL
- the extended list control record (ListEquates): CtlMemDraw(+0 of ext), CtlMemHeight, CtlMemSize, CtlList (handle/ptr/resID to the member array), CtlListBar (handle of the companion scroll bar). The standard CtlValue = DisplayTop; CtlData(word)=ViewSize, CtlData+2=DataSize.
- the ListRec (the public template the app fills): ListRect/ListSize/ListView/ListType/ListStart/ListCtl/ListDraw/ListMemHeight/ListMemSize/ListPointer/ListRefCon/ListScrollClr - copied into the control record at CreateList/NewList.
- viewport DP frame: DisplayTop/ViewSize/DataSize/memHeight/crect, re-fetched from the control record on each defproc entry (LockNLoad).

## INVARIANTS
- The scroll-bar VALUE and the list DisplayTop are kept in lockstep (value = top-1); the scroll bar is the SOURCE OF TRUTH for the visible window position, the list mirrors it.
- DisplayTop is clamped so the last full page is the maximum scroll position: top <= DataSize-ViewSize+1 (the 06-05-87 ListStart clamp) - the window never shows blank rows past the end.
- A single-member redraw must repaint ONLY that cell (parameter != 0), so selection changes don't flicker the whole list (the change-detect in ck_deselected only redraws members whose flag byte actually changed - Owen Rubin).
- The clip-cull is a pure optimization: it changes throughput, never which pixels result (a culled cell was fully outside the clip, so it would have drawn nothing).
- ViewSize is computed once at create (floor(height/memHeight)) unless the caller pre-set it; the manager trusts a non-zero caller value ('he knows what he is doing').
- An already-visible selection target is NOT re-scrolled to the top (the 21-Nov-88 fix) - scroll-into-view is minimal-movement.

## EVIDENCE
draw1Member (listmgr.asm) loops min(ViewSize,DataSize) members advancing crect by memHeight; the 25-Nov-90 clip-cull fetches the owner port clipRgn bbox and brl's past culled cells; setNewValue does _SetCtlValue(top-1) on CtlListBar; list_action dispatches part_act for the scroll parts; SelectMember2 compares GetCtlValue vs target and chooses move_it/down_one/no_move; CreateList computes ListView = rectHeight/listMemHeight when ListView==0. The dated fixes (06-05-87 ListStart clamp, 21-Nov-88 no-rescroll, 25-Nov-90 clip-cull) are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 List Manager Tool#28 listmgr.asm (draw1Member/setNewValue/SelectMember2/CreateList) - Dan Oliver (the viewport+scroll architecture), Owen Rubin (no-rescroll), Konstantin Othmer (scroll-bar coupling/NewControl2), Dave Lyons (clip-cull); (c) Apple 1986-93. occ. 1. Behavior understanding; no Apple code copied.
