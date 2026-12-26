# prim.hi.sticky_toggle_track - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
A 'sticky' (latching/toggle) control registers a TRACK routine (ctlAction = -1 at init) so the Control Manager's TrackControl hands the loop to the CDEF. The CDEF then OWNS the mouse until button-up:
  loop:
    GetMouse -> point; call our own testCtl(point) to learn in/out;
    if the in/out state differs from the current hilite, flip ctlHilite and redraw (drawCtl) so the button visibly presses/releases as the mouse drags in/out;
    WaitMouseUp -> still down? loop.
  on release: clear ctlHilite (low byte); if the mouse was INSIDE at release, set ctlValue=1 (selected) - otherwise leave value unchanged. The OWNER is responsible for later clearing value=0 + redrawing to 'un-select'. The icon always draws highlighted when ctlValue != 0 (so a latched button stays visibly pressed between tracks).
Key-equivalent path (ctlHandleEvent): for a sticky control a matched key-equiv must NOT do the normal HiliteControl(0) un-hilite; instead set value=1 and clear hilite (so the keyboard-activated latch matches the mouse-activated latch).

## DATA MODEL
- ctlAction = -1 marks 'has a track routine' (the Control Mgr calls it).
- ctlHilite (byte): the transient pressed state during track; ctlValue (word): the persistent latched state.
- sticky-ness = ctlFlag bit 4; initial value from template param #12.

## INVARIANTS
1. The track loop OWNS the event stream until WaitMouseUp returns false - no other dispatch runs (like the modal pump, but control-scoped).
2. hilite follows in/out DURING the drag (flip+redraw only on a state CHANGE, not every iteration - `eor ctlHilite; and #$00FF; beq no_change`) - avoids redundant redraws.
3. value latches ONLY on an IN-BOUNDS release; an out-of-bounds release leaves value unchanged (a drag-off cancels the toggle).
4. ctlValue != 0 forces the highlighted draw independently of ctlHilite - so the latch is visible after the track returns (the 3/16/92 + 18-Jun-92 Monte/DAL additions thread value through drawCtl + ctlHandleEvent).
5. The owner, not the control, resets value=0 (the control is a TOGGLE source, not a radio group - it does not auto-deselect).
6. The 15-Jul-92 DAL fix: a mislabeled branch made a NON-sticky control stay hilited - so the sticky vs non-sticky exit paths MUST be distinct (sticky: keep value, clear hilite; non-sticky: HiliteControl(0)).

## EVIDENCE
- IconButton.aii autoTrack: `ldy #Ctl.flag; and #$0010; bne is_sticky`; the `track_loop: GetMouse; jsr testCtl; eor [CtlPtr],Ctl.Hilite; and #$00FF; beq no_h_change; ... drawCtl; WaitMouseUp; bne track_loop`; the `released:` in-bounds value=1.
- initCtl: `and #$0010 ... lda #$FFFF; sta [ctlPtr],Ctl.action` (set track), value from template #12.
- ctlHandleEvent: the `WantIt: HiliteControl(14)` then sticky branch (value=1, clear hilite) vs `@not_sticky: HiliteControl(0)`.
- drawCtl: `ldy #Ctl.value; lda [CtlPtr],y; bne Hilite` (value forces hilited draw).

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/IconButton.aii` (autoTrack, the 3/16/92-15/7/92 sticky additions).
- Authors: Monte Benaresh (sticky icons, 1992), Dave Lyons.
- Leg / piece: GS/OS leg . tb.sysresources . occ.1
- Owned-redrawn: re-authored; no Apple code copied.
