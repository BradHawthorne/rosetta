# prim.hi.control_track_loop — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_track_loop`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, `_TrackControl`). No Apple code copied.
> ROLE: The Control Manager's canonical mouse-tracking loop — what `_TrackControl` runs after the button goes down inside a control. It locks onto the single part the mouse first pressed, then spins while the button is held: each pass it re-tests which part the cursor is over, hilites/unhilites only on a state EDGE, and calls the caller's action routine while the cursor stays over the selected part. Loop exits on button-up, does one last hit-test at the release point, unhilites, and returns the selected part code (or zero). An INDICATOR part (part-code bit $0080 — a scrollbar thumb / dial) is diverted OUT of the loop into a one-pass `_DragRect` drag instead of hilite-tracking.

## ALGORITHM
Setup: `CMStartup`; `getCtlHand` fetches + validates the passed control handle (null handle → `brl CMpop12bytes`, return early). Zero `RetCode` and `match`. Save the caller's grafport and switch to the control's window port (`to_wport` / `pushPort`). Convert the passed GLOBAL start point (`startx`,`starty`) to local via `to_local`.

Anchor: `testpart` at the start point → part code stored in `match`. If zero (`bne ck_indic` / else `brl exit`) the loop never runs — you must start ON a part. `ck_indic` copies the part into X and does `and #$0080`; if set (`bne indicator`) the control is an indicator and takes the one-pass drag path, otherwise fall into the loop.

`track_loop`:
1. `ckhit` — `testpart` at the current mouse (`xrat`,`yrat`); if the found part `cmp <match` matches keep it, else force it to 0 ("out of part"). Then `cmp <RetCode`: only if the state CHANGED, store the new state into `RetCode` and `brl setstate` (`_HiliteControl`) to redraw the part in its new hilite state.
2. If `RetCode` != 0 (cursor over the selected part), pass the part code in `param` and `jsr do_action` (call the action routine — see DATA MODEL for the action indirection).
3. `getratpos` (`_GetMouse`) → current mouse position.
4. `ckbutton2` — `_GetNextEvent` masked for button-up. If no up-event is dequeued, a fallback reads the `Btn0State` bit out of the event record's modifier word (the snapshot `_GetNextEvent` just wrote) instead of making a separate `Button()` poll; this is the 09-Apr-89 Steven-Glass fix that catches a button-up which generated no queued event (button already up on entry, or released between the queue scan and the check) and so never leaves a stray mouse-up sitting in the queue. Carry set = still down → `bcs track_loop`. Carry clear = released, returns the up event's local position.
5. On release: store the up position into `yrat`/`xrat`, `ckhit` once more at that point. If `RetCode` != 0, `setstate` with part=0 to unhilite the selected part, then `exit`. If `RetCode` == 0 (released outside the part), `exit1` → `do_action` to notify the action proc it went out of part.

Exit: `popPort` restores the caller's grafport; `CMpop12bytes` with a no-error flag returns `RetCode` as the part code.

Indicator path (one-way, "we pass through here only once per event"): `stx <RetCode`; `CMDispatch` `dragCntl` asks the defProc to drag its indicator. Super-control handling: if the defProc returns a nonzero low word AND the control is a super control (`ctlProc+2` high bit set), its returned HIGH word becomes `RetCode`. If the defProc handled the drag (nonzero) → `exit`. Otherwise default drag: `pushlimit_blk`, `thumbCntl` to compute params, optional `setup_drag`, `get_dragrect`, then `_DragRect` (drag pattern, start point, drag/bound/slop RECTs, axis param). Read the X/Y delta; if none → `exit`; else `posCntl` (`CMDispatch2`) repositions + redraws (or default `reposition`), then `exit1` → `do_action`.

## DATA MODEL
- `match` (word): the part the mouse first pressed — the ONLY part this session may ever select (the single-part lock).
- `RetCode` (word): current selection state, always either `match` or 0 (out of part). This is also the value returned to the caller.
- `xrat`/`yrat` (words): current mouse position, from `_GetMouse` during the loop and from the up-event during release.
- `action` (long, passed): the action-routine selector. 0 = perform no action; positive = call this pointer directly (`do_action` → `use_action`); -1 (negative) = defer to the control's own `CtlAction` field, which is itself 0 = none / positive = call `CtlAction` / -1 = call the defProc's `autoTrack`. This is the Control Manager's three-level action indirection.
- `ctlhand`/`Ctlptr`: the control handle and its dereferenced record pointer.
- part-code bit `$0080`: the INDICATOR flag that routes to the drag path instead of the hilite loop.

## INVARIANTS
- MUST-START-ON-A-PART / SINGLE-PART LOCK: `testpart` at the start sets `match`; if zero the loop is skipped entirely. Every `ckhit` forces the current part to 0 unless it equals `match` (`cmp <match / beq / lda #0`), so a session can only ever select the one part first pressed — the cursor cannot slide from one part into another. [channel: internal]
- HILITE ONLY ON A STATE EDGE: `ckhit` compares the freshly-computed part against `RetCode` and calls `setstate`/`_HiliteControl` ONLY when they differ (`cmp <RetCode / beq exit100`). The control redraws on enter/leave transitions, not on every mouse sample. [channel: side-effect (HiliteControl redraw)]
- ACTION FIRES ONLY WHILE IN-PART: `do_action` runs each loop pass only when `RetCode` != 0 (`lda <RetCode / beq skip1`); a continuously-called action routine sees calls exactly while the cursor is over the selected part, not while it has slid out. [channel: side-effect (action routine)]
- LOOP GATED PURELY ON BUTTON-UP: continuation is decided solely by `ckbutton2`. It first scans the `_GetNextEvent` up-queue; if nothing is dequeued it consults the `Btn0State` bit in the event record's modifier snapshot (the value `_GetNextEvent` already filled in) rather than a separate racy `Button()` call, so a button-up that produced no queued event is still detected and no stray mouse-up is left behind (the 09-Apr-89 fix). The release uses the up-event's local position for one final `ckhit`. [channel: HW-bus (mouse button / GetMouse / event queue)]
- INDICATOR = ONE-PASS DRAG, NOT THE LOOP: part-code bit `$0080` (`and #$0080 / bne indicator`) diverts to `_DragRect` exactly once ("One-Way Code … only once per event"); indicators reposition their thumb via `posCntl`/`reposition` instead of hilite-tracking. [channel: internal / side-effect (DragRect + reposition redraw)]
- FINAL UNHILITE + OUT-OF-PART NOTIFY + PORT RESTORE: on release a still-selected part (`RetCode` != 0) is unhilited (`setstate` part=0) before exit; a released-outside case (`RetCode` == 0) instead calls `do_action` to tell the action proc it is out of part. Every exit restores the caller's grafport (`popPort`); a null handle is rejected up front. The returned part code is `RetCode`. [channel: side-effect (grafport) / output (return part code)]

## IMPROVEMENT
none

## EVIDENCE
ControlMgr.asm `TrackControl PROC` (label at the `TrackControl` proc; dispatch-table entry `DC.L TrackControl-1  15` = Control Manager function $15 — the `15` in the FPT comment column is HEX (the column runs …E, F, 10, 11… up through $26/$2A), so this is tool set $10 / function $15, i.e. toolcall `_TrackControl` $1510; decimal-15 / $0F is ShowControl, not this routine). Anchor: `jsr testpart / sta <match / bne ck_indic … brl exit`; `ck_indic tax / and #$0080 / bne indicator`. Loop: `track_loop jsr ckhit`, `lda <RetCode / beq skip1 / … jsr do_action`, `jsr getratpos`, `jsr ckbutton2 / bcs track_loop`, release `jsr ckhit / lda <RetCode / beq exit1 / lda #0 / jsr setstate`. `ckhit` (`lda <yrat / ldx <xrat / jsr testpart … cmp <match / beq ck_hilite / lda #0`, then `ck_hilite cmp <RetCode / beq exit100 / sta <RetCode / brl setstate`). `indicator stx <RetCode … ldx #dragCntl / jsr CMDispatch …` super-control check `ldy #ctlProc+2 / lda [<ctlPtr],y / bpl @NotSuper`, default drag `_DragRect`, `ldx #posCntl / jsr CMDispatch2 / … jsr reposition / exit1 jsr do_action`. Supporting: `testpart` (`testCntl` defProc call, INVIS/`C_HILITE` active check), `setstate` (`_HiliteControl`), `ckbutton2` (`_GetNextEvent` mask 4 + `Btn0State`), `getratpos` (`_GetMouse`), `do_action` (action / `CtlAction` / `autoTrack` three-level indirection). Labels verified against ControlMgr.asm; the file is CR-terminated so labels — not line numbers — are authoritative.

## PROVENANCE
GS/OS 6.0.1 Control Manager (GSToolbox/ControlMgr/ControlMgr.asm, `TrackControl` / `_TrackControl`). Apple 1988-92 (change-history entries by Steven Glass, James P. Mensch; TS3 edits 8-Dec-91). occ. 1 (NEW; the canonical control mouse-tracking loop — single-part lock + edge-only hilite + in-part action + indicator DragRect diversion — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07). Cross-refs: `do_action` (the action-routine three-level indirection), `testpart` (`testCntl` part hit-test), `setstate`/`_HiliteControl` (the part-hilite redraw).
