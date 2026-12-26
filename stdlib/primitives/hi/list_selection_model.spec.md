# prim.hi.list_selection_model - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The canonical THREE-MODE list selection model, chosen by the modifier keys held at mouse-down and bounded by the control's single-vs-multi flag. A per-member flag byte carries SELECTED (MEM_SEL), DISABLED (MEM_DISABLE), and NEVER-SELECTABLE (MEM_NEVER); selection is a stateful sweep over a range that flips MEM_SEL and repaints only the members that changed.

Mode pick (list_drag, at mouse-down, reading $C025 for Cmd+Shift):
- SINGLE mode (control flag bit1 set, OR no modifier): the clicked member becomes the SOLE selection (startRange=endRange=curMember) - everything else is deselected.
- COMMAND / RANDOM (toggle) mode (Cmd down, multi-select control): startRange = $FFFF sentinel ('no deselections') - the clicked member's MEM_SEL is TOGGLED, all others left untouched (discontiguous multi-select).
- SHIFT / RANGE (extend) mode (Shift down, multi-select): selection is the contiguous range [min(anchor,cur) .. max(anchor,cur)]; the ANCHOR (hookMember) is found at drag-start as the existing-selection extremum opposite curMember (findFirst with $0001=first-selected, $FFFF=last-selected); dragging re-evaluates the range live.

The sweep (ck_deselected, run over the range via the list iterator):
- For each member index: in RANGE mode, members INSIDE [startRange..endRange] get MEM_SEL set, members OUTSIDE get it cleared (this both selects the new range AND deselects the old). In COMMAND mode (startRange<0 sentinel) only curMember is flipped, others untouched. In SINGLE mode startRange=endRange=curMember.
- DISABLED gate: before storing MEM_SEL, if the control's TEST_MEM_NEVER flag is set AND the member has MEM_NEVER, FORCE MEM_SEL off (a never-selectable member can never become selected, even inside a range).
- CHANGE-DETECT (Owen Rubin): compare the new flag byte to the old; only if it actually changed, redraw THAT member (draw1Member single-cell) - no flicker on no-op flips.

Live tracking: a mini poll loop (getMpoint via GetNextEvent) re-runs hitTest + (if the member under the cursor changed) re-evaluates the range, until a button-up event - so a shift-drag continuously extends the selection.

## DATA MODEL
- member flag byte: MEM_SEL($80), MEM_DISABLE($40), MEM_NEVER($20).
- control flags: single-mode (CtlFlag bit1), TEST_MEM_NEVER (CtlFlag $0040).
- drag DP state: curMember (under cursor), hookMember (the shift anchor), startRange/endRange (the selection span; startRange<0 = command-mode 'no deselect' sentinel), constraint (the mode handler addr-1, pushed+rts'd to).
- $C025 = the live Cmd/Shift key state read at drag-start.

## INVARIANTS
- A disabled-never member (MEM_NEVER + control's TEST_MEM_NEVER) can NEVER be selected, even when swept into a range (the 25-Jan-89 HY ordering: check the control's TEST_MEM_NEVER bit BEFORE the member's MEM_NEVER).
- Only CHANGED members are redrawn (compare old vs new flag byte) - selection never flickers unchanged cells (Owen Rubin).
- The shift anchor is the existing-selection extremum OPPOSITE the new click, captured once at drag-start (findFirst), so a shift-drag extends from a stable anchor.
- The mode is latched at mouse-DOWN ($C025 read once) and held for the whole drag (constraint) - mid-drag modifier changes don't switch modes.
- COMMAND mode is purely additive/toggling (the $FFFF startRange sentinel suppresses all deselection); SINGLE/RANGE modes deselect outside the range.
- The selection sweep is presentation-coupled but STATE-authoritative: it WRITES MEM_SEL into the member records (the one true selection state), then repaints - the flags are the model, the pixels follow.

## EVIDENCE
list_drag reads $00C025 & COMMAND+SHIFT and picks single-/random-/range-1 handlers; ck_deselected flips MEM_SEL by inside/outside-range with the $FFFF 'no deselect' sentinel and the TEST_MEM_NEVER/MEM_NEVER gate, and only draw1Member's the member if (newflag != oldflag); findFirst($0001/$FFFF) locates the anchor; the poll loop re-hitTests until lastEventCode==buttonUp. The dated fixes (25-Jan-89 HY MEM_NEVER ordering, 21-Nov-88 OR no-rescroll, Owen Rubin change-detect) are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 List Manager Tool#28 listmgr.asm (list_drag/ck_deselected/findFirst/SelectMember) - Dan Oliver (the model), Owen Rubin (MEM_NEVER + change-detect), Harry Yee (MEM_NEVER ordering); (c) Apple 1986-93. occ. 1. Behavior understanding; no Apple code copied.
