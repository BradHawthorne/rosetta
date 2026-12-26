# prim.hi.segmented_datetime_control — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.segmented_datetime_control`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: A custom CDEF: a single multi-field editable date/time control -- the HI front-end for SETTING the RTC. The user selects a field (month/day/year/hour/minute/second/AM-PM), edits it by spin arrows or keystrokes, and the control carries a live GS/OS date record; the Control Panel's clock-set UI is built on this.

## ALGORITHM
ONE control draws a fixed-pitch Pascal display string (e.g. 'AUG 29 1989  10:20:43 AM') over a permanent frame, with spin arrows at the right. It is configurable to time-only / date-only / both via the low 2 bits of ctlFlag (01=time,10=date,11=both), and 12 vs 24-hour via ctlMoreFlags bit0. MESSAGE DISPATCH (cdef_dispatch instance, msgs 0..19): draw(0) -- build the display string (-> build via calendar/format), MoveTo + numeric-spacing DrawString, draw the permanent frame, then if ACTIVE hilite the current field (-> monospace_field_geometry invert) + draw the active arrow icon, else set a dimmed flag + PaintRect through a 50/50 dim pen-mask. testCtl(2) -- hit-test the two arrow sub-rects then each string field (-> monospace_field_geometry), and on a string-field hit call MakeThisCtlTarget to grab keyboard focus. initCtl(3) -- seed a default date record, set ctlAction=-1 so the Control Mgr routes arrow tracking to this defproc's autoTrack, read $34/$35 from BRAM to pick the format table + 12/24 flag, derive cwidth (CharWidth '0'), compute the arrow pixel position, pick 320/640 icon width from GetMasterSCB, and set the control rect bottom from rect_height. autoTrack(8) -- press-and-hold spin (-> autorepeat_spin_track). handleEvent(13) -- key routing: numerals -> digit roll-in (-> digit_rollin_numeric_entry); TAB -> next field or pass target to next control (MakeNextCtlTarget + CallCtlDefProc handleTab); L/R arrows -> move active field via the part_prev/part_next links; up/dn arrows -> bump value (-> change_value). changeActivity(14)/stateChange(19) -- show/hide arrows + invalidate rect on window activate/deactivate. handleTab(17) -- on receiving target, hilite first field. notifyMultipart(18) -- set drawFlag=2 to swallow the SECOND of the Control-Mgr's double draw-on-show (a documented CtlMgr quirk workaround). recSize(12) -- return ctlSize. Every message except recSize runs inside a GrafPort + PenState save/restore bracket (GetPort/SetPort to ctlOwner's port, GetPenState/PenNormal/SetPenSize ... SetPenState/SetPort on exit).

## DATA MODEL
TDCtlRec = standard 62-byte control record (-> control_record) + private extension: dateRec (8-byte GS/OS time record), cwidth (char pixel width), arrowPos (arrow x rel to ctlRect), currPart (active field part-code), formatRef (short ptr to format table), drawFlag (double-draw guard). part codes 32..(am_pm) for fields + part_up/part_down for arrows; ctlMoreFlags bit0=24hr, bit1=dimmed, bit15=FCtlTarget. Arrow icons = 3 PixelMap images (inactive/up-active/down-active) drawn via PPToPort, portSCB+rowBytes patched at init for 320/640.

## INVARIANTS
- DOUBLE-DRAW-ON-SHOW IS SWALLOWED: notifyMultipart(submsg 2) sets drawFlag=2 so the draw routine ignores the 2nd of the CtlMgr's two draw calls (the 1st has the wide vis-rgn and draws correctly; the 2nd has a clipped vis-rgn). [channel: side-effect (one draw, not two)]
- TARGET == KEYBOARD FOCUS: a click in a string field calls MakeThisCtlTarget; TAB past the last field calls MakeNextCtlTarget and forwards handleTab; only the target field is hilited. [channel: side-effect (target handle), output (hilited field)]
- CALLER'S DRAW ENVIRONMENT IS RESTORED: every dispatched message brackets GrafPort + PenState (save on entry, restore on exit) so the defproc never leaks pen/port state to the Control Mgr -- EXCEPT recSize, which exits early before the bracket is armed. [channel: side-effect (port/pen revert==0)]
- TYPE BITS GATE LAYOUT: ctlFlag low-2-bits choose time-only/date-only/both and ctlMoreFlags bit0 chooses 12/24hr; the field set + display width follow (-> linked_field_layout_patch). [channel: output (which fields shown)]
- ACTION-PROC = -1 ROUTES TRACKING HERE: initCtl sets ctlAction to $FFFFFFFF so the Control Mgr calls autoTrack in THIS defproc for the arrows. [channel: record-layout]

## IMPROVEMENT
none

## EVIDENCE
time.date.ctl: proc_table (draw/testCtl/initCtl/autoTrack/recSize/handleEvent/changeActivity/handleTab/notifyMultipart/stateChange); draw @draw (build_string, MoveTo, SetFontFlags #2 numeric, DrawString, draw_frame, invert_part, draw_arrow_icon, dim_pen_mask PaintRect on inactive); testCtl (set_arrow_rect + per-field set_field_rect loop, MakeThisCtlTarget $2810); initCtl (init_date_rec copy, ctlAction=-1, ReadBParam $34 -> format1/2/3, ReadBParam $35 -> ctlMoreFlags bit0, CharWidth '0' -> cwidth, GetMasterSCB icon width, set_ctl_rect); notifyMultipart drawFlag=2 'ignore 2nd draw'; the GetPort/SetPort/GetPenState/PenNormal/SetPenSize entry + SetPenState/SetPort exit; the move_dist callee-pops exit. TimeData.aii dctl/tctl templates carry time_date_defproc + ctlInvis+type. time.aii ccc creates them via NewControl2; hem feeds key events via SendEventToCtl + FindTargetCtl.

## PROVENANCE
Monte Benaresh (time.date.ctl, the custom control, orig from ArchiverGS 26-Aug-89; 14-Jan-91 'permanent frame' + double-draw fixes). Hosted by time.aii (Michael V. Stein, 30-Mar-90). (C) Apple 1989-1992. occ. 1 (NEW; the multi-field editable date/time spinner CDEF).
