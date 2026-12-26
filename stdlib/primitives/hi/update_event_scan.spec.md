# prim.hi.update_event_scan — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.update_event_scan`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The Window Manager's update-event synthesizer — `CheckUpdate`. Called by the event loop on every poll, it turns accumulated per-window damage into (at most) ONE update event: it walks the z-ordered window list from the frontmost window down the `wNext` chain and stops at the FIRST window that is both (a) visible (`F_VIS`) and (b) has a non-empty `wUpdateRgn`. For that window it stuffs event code 6 (updateEvt) plus the window's GrafPort pointer into the caller's event record and returns TRUE. It is a NON-DESTRUCTIVE peek: it only *tests* the update region (never clears it), so the same window re-reports on every subsequent poll until the app brackets the redraw with BeginUpdate/EndUpdate. If no visible, damaged window exists it returns FALSE and leaves the event record untouched.

## ALGORITHM
`CheckUpdate(eventRecPtr:long) -> word`. Take `IncBusyFlg` and swap to the WMgr direct page (standard WMgr toolbox prologue), then copy the caller's event-record pointer into `workptr`. Seed `wind := topwind` (the head of the window list = the frontmost/topmost window). Loop (`lop`): if `wind` is null (`ora` of both pointer words is zero) fall through to `exit` with A=0 (no update). Otherwise call `testVis` (reads `[wind]+wFrame`, ANDs `F_VIS $0020`); if not visible branch to `nextwind`. If visible, push the `wUpdateRgn` handle via `pushandle` (`ldy #wUpdateRgn+2`) and call `_EmptyRgn`; `_EmptyRgn` returns TRUE when the region is EMPTY, so `bne nextwind` skips undamaged windows. The first window that survives BOTH gates is the hit: store `6` into `[workptr]` (the event record's `what` field = updateEvt), compute the port pointer with `get_portptr` (window record base + `wPort`), and write that long into the event record at `message`; load A := TRUE and branch to `exit`. `nextwind` advances `wind := [wind]+0` (the `wNext` link at offset 0) and loops. `exit` stores A into the return slot and pops the 4-byte argument (`pop4bytes`), returning TRUE ($FFFF) on a delivered update event or FALSE(0) when none was found.

## DATA MODEL
- **Window list:** singly-linked, head = `topwind` (frontmost), link field `wNext` at record offset 0 (0 = bottom/end). Head-to-tail traversal == z-order top-to-bottom.
- **Window record fields read:** `wNext` (0, next-window pointer); `wPort` (=`wNext`+4, the embedded GrafPort → public WindowPtr = record base + `wPort`); `wUpdateRgn` (handle of the area needing redraw); `wFrame` (frame-flags word; `F_VIS` = $0020).
- **Event record fields written (on hit only):** `what` (offset 0) := `6` (updateEvt); `message` (offset `message` = `what`+2, a long) := the window's GrafPort pointer. `when` / `where` / `modifiers` are left untouched.
- **Return:** word — TRUE ($FFFF) = an update event was written into the caller's record; FALSE (0) = no visible damaged window.

## INVARIANTS
- FRONT-TO-BACK FIRST-MATCH: the scan starts at `topwind` and follows `wNext`, and it STOPS at the first qualifying window — so the frontmost damaged window is reported before any window behind it, and only one update event is emitted per call. [channel: internal]
- TWO-GATE FILTER (visible AND non-empty): a window qualifies only if `F_VIS` is set AND `_EmptyRgn(wUpdateRgn)` is FALSE. Invisible windows (`testVis` fails) and windows with no accumulated damage (`_EmptyRgn` TRUE) are skipped via `nextwind`. [channel: internal]
- NON-DESTRUCTIVE PEEK: `CheckUpdate` only TESTS the update region (`_EmptyRgn`); it never empties or mutates `wUpdateRgn`. The region is cleared later by the app's BeginUpdate/EndUpdate bracket, so the same update event re-fires on every poll until the app services it. [channel: side-effect]
- EVENT-RECORD MUTATION ONLY ON HIT: on a match it writes `what`=6 and `message`=portPtr into the caller's event record; on no-match (`exit` with A=0) the record is left untouched and FALSE is returned. [channel: side-effect]
- PORT POINTER, NOT RECORD BASE, IN `message`: the value delivered is `get_portptr` = window record base + `wPort`, i.e. the GrafPort pointer that the application knows as its WindowPtr — not the internal record base used to walk the list. [channel: output]
- REENTRANCY-GUARDED PROLOGUE: entry takes `IncBusyFlg` and swaps to the WMgr direct page before touching `topwind`/`workptr`, matching the standard Window Manager toolbox-call discipline. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`windmgr.asm` (GSToolbox\WindMgr), tool call `$0A0E` (`DC.L CheckUpdate-1`). `CheckUpdate PROC`: `IncBusyFlg` + `phd`/`tcd` prologue; `workptr` loaded from the `eventRec` stack arg; `lda <topwind` seeds the `lop` loop; `ora <wind+2 / beq exit` null-terminates the walk; `jsr testVis / beq nextwind` visibility gate; `pha / ldy #wupdateRgn+2 / jsr pushandle / _EmptyRgn / pla / bne nextwind` damage gate; `lda #6 / sta [<workptr]` sets the updateEvt code; `jsr get_portptr` then `ldy #message / sta [<workptr],y` (+`iny iny / txa`) writes the port pointer; `lda #TRUE / bra exit`; `nextwind` reads the next-window pointer via `ldy #2 / lda [<wind],y` + `lda [<wind]` (the `wNext` long at offset 0); `exit sta RetFlag,s / phb / jmp pop4bytes`. Helpers: `testVis PROC` (`ldy #wframe / lda [<wind],y / and #F_VIS`), `get_portptr PROC` (`adc #wport`), `pushandle PROC` (pushes the 4-byte handle at `[wind],y` downward). Equates (`WindMgrEquates.asm`): `wNext equ 0`, `wPort equ wNext+4`, `wUpdateRgn` (=`wContRgn`+4), `wFrame`, `F_VIS equ $0020`, `message equ what+2`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; every label + equate source-verified against windmgr.asm / WindMgrEquates.asm.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox\WindMgr\windmgr.asm, `CheckUpdate`, tool call $0A0E). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the update-event synthesizer that converts retained-mode damage into event code 6). Cross-refs: `prim.hi.dirty_region_invalidate` (InvalRect/InvalRgn — how `wUpdateRgn` accumulates the damage this scan reports), `prim.hi.update_visrgn_swap_bracket` (BeginUpdate/EndUpdate — the bracket that finally CLEARS `wUpdateRgn`, ending the re-report), `prim.hi.window_record` (the `wNext`/`wPort`/`wUpdateRgn`/`wFrame` record layout walked here).
