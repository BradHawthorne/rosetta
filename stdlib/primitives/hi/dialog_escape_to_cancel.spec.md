# prim.hi.dialog_escape_to_cancel — CANONICAL SPEC (the modal-dialog filterproc convention: Escape == Cancel (with a visible button flash); null event == let the caller do background work)

**CANONICAL PRIMITIVE:** prim.hi.dialog_escape_to_cancel
**TAGS:** {level: hi-behavior, form: asm}  DOMAIN: hi/

> MODE-S source-input distillation of the GS/OS 6.0.1 Namer CDEV's rename-dialog filterproc (rename.aii fek/fek_waiting, MVS 1990 + DAL 1992). Owned-redrawn. A modal-dialog filterProc that realizes two Apple Human-Interface conventions: (1) the ESCAPE key is equivalent to clicking the Cancel button (and the button is FLASHED so the user sees it), and (2) a NULL event is signalled to the caller (via a flag) so the caller can perform background work between events.

## ALGORITHM (language-neutral, owned-redrawn)

The filterProc runs in the Dialog Manager's context (see prim.hi.modal_filter_hook for the context-acquire + return-flag frame). Within that frame:

1. NULL EVENT -> SIGNAL BACKGROUND: if the event is a null event, set a caller-visible flag (eflag = 1 for the plain form; or a configured value via a self-modified word for a 'handle nulls' variant) and (optionally) report 'handled' so the caller's modal loop knows it was an idle tick — letting the caller interleave work (a live rescan, a wait-for-printer poll). [fek/fek_waiting: the null branch; the handle_nulls self-mod word selects whether the null is reported handled.]
2. KEY EVENT -> TEST FOR ESCAPE: on a keyDown/autoKey, extract the character (message & $ff); if it is ESC ($1b):
   a. find the Cancel button control (GetControlDItem for the Cancel item id);
   b. HiliteControl it to the pressed state, then back to normal — a visible FLASH so the user sees the Cancel happen;
   c. set the caller-visible flag to the 'escape' marker ($ffff).
   [fek2/fek3: cmp #$1b; the double _HiliteControl flash; eflag=$ffff.]
3. OTHERWISE: report 'not handled' (let the Dialog Manager process the event normally). [fek4.]
4. The caller's modal loop reads the flag after ModalDialog returns: $ffff => treat as Cancel; 1 => a null tick (do background work, loop); else => the real item hit. [rtp2/wfp.]

## DATA MODEL
- the event record (via the filterproc frame's eventptr): {what, message, ...}.
- the caller-visible flag (eflag): 1 = null tick, $ffff = escape/cancel, unchanged = a normal event.
- the Cancel button's dialog-item id (a constant, here item 2).
- (optional) a self-modified 'handle_nulls' word selecting the null-event report value (the fek vs fek_waiting variants share one body via the self-mod).

## INVARIANTS
1. ESCAPE EQUALS CANCEL: ESC is mapped to the Cancel button, not merely 'dismiss' — the SAME control the Cancel button names is activated, so the cancel path is identical to a click. (Apple-HI convention.) [the GetControlDItem(cancel)+HiliteControl.]
2. FLASH THE BUTTON: the Cancel button is hilited-then-unhilited so the user SEES the cancel — feedback, not a silent dismiss. (Apple-HI convention: show the user what their keystroke did.) [the double _HiliteControl.]
3. NULL EVENT IS REPORTED TO THE CALLER: the filterproc signals a null tick so the caller's modal loop can do background work — the modal loop is cooperative, not a dead block. [eflag=1.]
4. EXTRACT THE CHAR LOW-BYTE: the key char is message & $ff (the high bits carry modifiers/keycode); ESC is $1b. [and #$ff/cmp #$1b.]
5. DEFAULT IS NOT-HANDLED: any event that is not a null and not ESC is passed through unhandled so the Dialog Manager's normal processing runs. [the x=0 default.]

## EVIDENCE
- fek: `lda [eventptr]/bne fek1 (not null)` -> `lda #1/sta >eflag` (null) -> report handle_nulls.
- fek_waiting/fek: the `lda #$ffff/bra common` vs `lda #0/bra common` then `sta >handle_nulls` self-mod selecting the null-report value.
- fek2/fek3: `cmp #keyDownEvt|autoKeyEvt`; `ldy #2/lda [eventptr],y/and #$ff/cmp #$1b`; GetControlDItem(cancel #2); two `_HiliteControl` (press then normal); `ldx #$ffff/txa/sta >eflag`.
- rtp2: after _ModalDialog, `lda eflag/bmi rtp2a (escape->cmd close)/bne rtp2 (null->loop)`.

## PROVENANCE
GS/OS 6.0.1 AppleTalk Namer CDEV — Michael V. Stein (the filterproc), David A. Lyons (the 25-Aug-92 I-beam bit + handle_nulls self-mod). The Escape=Cancel + flash conventions are Apple Human Interface Guidelines (Apple's unified HI, all platforms). (c) Apple 1990-1992. occ. 1. OCC-BUMP prim.hi.modal_filter_hook (the host idiom). MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm house body inside the modal_filter_hook frame: `_FilterEscToCancel &cancelItemId` (the null->flag + ESC->GetControlDItem+flash+flag). INPUT: the frame's eventptr + the cancel item id; OUTPUT: eflag (1 null / $ffff escape / unchanged); CLOBBERS: A/X/Y within the frame.
