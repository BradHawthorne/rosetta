# prim.hi.centered_modal_alert - CANONICAL SPEC (GS/OS-leg, screen-mode-centered modal alert)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED. Behavior re-stated in our own words.

## ALGORITHM (language-neutral)
Display a one-button (OK) modal alert whose text is a caller-supplied pascal string, HORIZONTALLY CENTERED for the current screen width (320 or 640), and whose presentation suppresses background-window highlighting while it is up:
  (1) Entry chooses CAUTION vs STOP via a flag (a sec/clc entry pair rotates the wanted type into a saved bit; damE=caution, dam=stop).
  (2) Save the message-string pointer; InitCursor (reset to arrow).
  (3) READ the screen mode (a pre-captured MasterSCB-bit-7 flag): width = 320 or 640.
  (4) Compute the alert's LEFT edge = (screenWidth - alertWidth)/2 and the RIGHT edge = left + alertWidth, and patch those into the alert TEMPLATE's rect (the template is a static, run-time-mutated dialog template: rect + id + 4 stage bytes + item-list ptr + substitution ptrs).
  (5) DISABLE window highlighting: WindowGlobal($0001) (push old, set the disable flag).
  (6) Invoke the toolbox alert: CautionAlert(template,filter) or StopAlert(template,filter) per the saved type.
  (7) RE-ENABLE window highlighting: WindowGlobal($FFFE) (restore).
  (8) Discard the item-hit (single OK) and return.
The alert TEMPLATE is built/patched in static storage (not from a resource) so the rect can be re-centered each call.

## DATA MODEL
- the template: damtemp = { top, left, bottom, right (left/right patched per call), id, 4 stage bytes ($80 each = always-this-text), itemListPtr, substitutionPtrs[3] }.
- the item list: an OK button item (button rect + 'OK' text) + a static text item (StatText+ItemDisable) bound to the caller's message ptr.
- inputs: [A,Y] = ptr to the pascal message string; the entry (dam vs damE) selects stop vs caution.
- screenF: the pre-captured MasterSCB sign bit ($8000 => 640 mode).
- WindowGlobal flags: $0001 = disable highlighting, $FFFE = enable.

## INVARIANTS
1. CENTER FOR THE LIVE MODE: the left edge is (screenWidth - alertWidth)/2 where screenWidth is read from the MasterSCB at alert time (320 vs 640) - the rect is recomputed every call, never hard-coded, so the alert is centered in both modes. [the screenF branch.]
2. HIGHLIGHT-DISABLE IS BALANCED: WindowGlobal($0001) disable BEFORE the alert and WindowGlobal($FFFE) enable AFTER must pair exactly - the background window highlight state is restored on every exit path (so a modal alert never leaves a window de-highlighted).
3. CURSOR RESET BEFORE MODAL: InitCursor before the alert guarantees the arrow cursor (not a watch/I-beam left over) while the modal is up.
4. CAUTION-VS-STOP BY ENTRY: the two entry points (dam=stop, damE=caution) set a saved type bit so one body serves both alert icons; the type is captured at entry (ror into damF) and read at the dispatch.
5. TEMPLATE IS RUNTIME-MUTABLE: the dialog template lives in writable static storage (its rect is patched per call) - distinguishing this from a fixed rAlert resource.

## EVIDENCE
- dam/damE: the sec/clc + `ror damF` type capture; InitCursor; the `lda screenF / bpl dam1` 320-vs-640 left-edge select with #(320-damw)/2 and #(640-damw)/2; the `sta damtemp+2 / ... sta damtemp+6` rect patch; WindowGlobal $0001 (dwh) before and $FFFE (ewh) after; CautionAlert vs StopAlert by damF; the trailing `pla` discarding the item hit.
- damtemp: the static template with the 4 $80 stage bytes + the okitem button + the damstr StatText+ItemDisable bound to dammsg.
- ported-from-NetPrinter comment (MVS 4/3/91) = the shared-across-CDEVs reuse evidence.

## PROVENANCE
Tim Harrington (TGH) + Scott Kuechle (orig 1.0); Monte V. Stein (MVS); Brian Kowalski (BAK); Michael V. Stein; (C) Apple 1988-1992. MODE-S owned-redrawn. occ. 1.
