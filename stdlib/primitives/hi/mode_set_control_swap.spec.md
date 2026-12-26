# prim.hi.mode_set_control_swap -- CANONICAL SPEC (one panel, several modes, each a control-subset shown/hidden)

**CANONICAL PRIMITIVE:** `prim.hi.mode_set_control_swap`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S distillation of the Media Control NDA unit. Owned-redrawn.
> A single window cycles through several display MODES (e.g. default radio-button transport, no-track-button, line-edit in/out-point entry, volume). Each mode owns a SUBSET of one shared control list; switching mode ERASES the outgoing subset's controls (a contiguous index range) and reveals the incoming mode's set. Embedded line-edit controls are DEACTIVATED as they hide.

## ALGORITHM (language-neutral, owned-redrawn)
1. all controls for all modes live in one Chandle[] array, grouped into contiguous index ranges per mode {RadioCS..RadioCE, NoM2BStart..End, LineEditCS..CE, ScrollCS..CE}.
2. NewNDAMode(oldMode): CASE oldMode -> EraseControl over the outgoing mode's index range(s). For a mode whose set includes LINE-EDIT controls, additionally LEDeactivate each (passing the control's title handle as the LE record) and CLEAR the visible/active more-flag bit ($7FFF mask) so a hidden field stops drawing its caret.
3. advance NDAMode (the round-robin 1->2->3->4->1), then the caller draws the new mode's controls (the incoming range becomes visible).
4. mode-specific chrome (DrawTime) repaints the window frame/labels for the active mode.

## DATA MODEL
- Chandle[]: the shared control-handle array; per-mode contiguous index ranges (the *CS/*CE bounds).
- NDAMode: the current mode (round-robin index).
- the line-edit controls' more-flags (the activate/visible bit).

## INVARIANTS
- modes share ONE control list; a mode = a contiguous index range into it (no per-mode separate window).
- switching mode ERASES the outgoing range and reveals the incoming range (mutually exclusive visibility).
- hiding a line-edit control DEACTIVATES it (LEDeactivate + clear the active more-flag) so it stops blinking/eating keys.
- mode order is a fixed round-robin (the 'MORE' button steps it).

## EVIDENCE
NewNDAMode at MediaCtlUNIT.pii (IMPLEMENTATION): the CASE oldMode with EraseControl over RadioCS..CE / NoM2BStart..End / LineEditCS..CE / ScrollCS..CE, the LEDeactivate + `SetCtlMoreFlags(bitand($7fff, GetCtlMoreFlags(...)))` on the line-edit controls, NDAMode:=2/3/4/1 cycling. The NDA's '+/-' + 'MORE' buttons drive it (history 1.0d19).

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl MediaCtlUNIT.pii -- Dan Hitchens (DDH). (C) Apple 1988-1990. occ. 1.

---
