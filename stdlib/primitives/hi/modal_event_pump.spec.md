# prim.hi.modal_event_pump - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The modal interaction model: a blocking loop that OWNS the event stream until an ENABLED item is hit, then returns that item's ID (and, in the 2-form, its part code). It is the canonical 'run a self-contained interaction to a decision' primitive.

Loop body (per iteration):
1. Pre-conditions: assert the front window IS a modal dialog of the expected dlgtype (else error, never steal events); save+set the port to the dialog, origin (0,0).
2. Idle work: _SystemTask (let DAs run) + blink the active edit-line caret (LEIdle on the edittextID item) - cooperative multitasking inside the modal block.
3. Fetch: GetNextEvent with an event mask that EXCLUDES application events ($0FFF) - the dialog claims only system/UI events.
4. FILTER chaining (the extensibility seam): if a user filterProc is supplied, call it first (it may consume the event and force a return); a hi-bit flag on the filterProc pointer (bit31) requests the STANDARD filter run AFTER a non-consuming user filter; with no user filter, the standard filter runs. The standard filter implements the universal conventions: Return -> click the default button; Cmd-X/C/V -> Cut/Copy/Paste on the active edit line.
5. DISPATCH by event.what through a what-code-indexed jump table (the call_dispatch DATA-twin; most slots route back to the loop top). Handlers: mouse-down (FindWindow->FindControl->by part code: LEClick for edit lines, no-track for static/user/icon, TrackControl else / scroll-action for arrows; beep if outside the dialog), key-down (Tab cycles the active edit line; Cmd+arrow passes through; else LEKey to the active edit line), update (BeginUpdate/DrawDialog/EndUpdate), activate (LE activate/deactivate the edit item).
6. ENABLE-TEST gate: an item is 'hit' only if its stored itemType lacks the ItemDisable bit; a disabled item is swallowed (itemHit:=0) and the loop continues. On a real hit, itemHit:=ctl->refCon.loword and the loop exits.

## DATA MODEL
- the Event record (what/message/when/where/modifiers), local to the pump.
- EventTable: what-code -> handler-addr-1 (pha/rts trampoline), unused codes -> loop-top.
- filterProc pointer doubles as a flag word: bit31=also-run-std-filter, bit30=do-I-Beam-cursor-tracking.
- pump state in the dialog-mgr DP globals: PartCodeHit (returned by the 2-form), IBeamFlag (latched cursor shape).

## INVARIANTS
- The pump returns ONLY on an enabled-item hit (or error); disabled hits and all non-item events keep it looping - the caller sees an atomic 'which item did the user choose'.
- It must NEVER claim events for a window that is not its modal dialog (the WindowIsDialog precondition; mouse-down outside -> beep, not handled).
- The active edit line is tracked by an ID stored in the window record (edittextID), not by a pointer - so item removal/Tab can retarget it safely.
- draw paths (UpdateEvent) are pure presentation: BeginUpdate/DrawDialog/EndUpdate mutate no item semantic state - the look-only basis at the dialog granularity.
- Default-button activation is visual-then-logical: hilite/unhilite the button THEN return its ID, and only if it is visible, active, and enabled.

## EVIDENCE
EventTable (Modal.asm) is a what*2 indexed dc.w table; the filter-chaining bit tests (filterProc+2 & $8000 / & $4000-as-bit30); EnableTest masks ItemDisable from ctl->refCon-stored type; StdFilterProc maps Return->defbutID and Cmd-XCV->Dlg scrap. The 13-Jul-88 IsDialogEvent fix (claim only wInContent) and the 11-13-89 'do not suck off app events' fix are source-grounded forms of the do-not-over-claim invariant.

## PROVENANCE
GS/OS 6.0.1 Dialog Manager v3.3 Modal.asm - Jean-Charles Mourey, Steven Glass, Dan Hitchens, Harry Yee, David A. Lyons; (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied.
