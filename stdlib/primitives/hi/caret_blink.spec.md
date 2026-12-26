# prim.hi.caret_blink — CANONICAL SPEC (tick-budgeted idle-toggled text caret)

**TAGS:** {level: hi-behavior, form: spec-only}  DOMAIN: hi/

> MODE-S distillation of GS/OS 6.0.1 LineEdit LEIdle/ShowCaret/HideCaret/DrawCaret. Owned-redrawn. The reusable blinking-insertion-caret state machine driven by an idle pump and an absolute tick deadline.

## ALGORITHM (language-neutral, owned-redrawn)
The caret is a single inverted 1-pixel-wide rectangle at the insertion point, toggled on a system-controlled cadence. State: carAct (the record is in a caret-eligible state), carOn (the caret is currently drawn), carTime (the absolute TickCount deadline of the next toggle).
- IDLE pump: if !carAct return. If TickCount < carTime return (deadline not reached; 32-bit compare hi-word-then-lo-word). Else fetch the system caret cadence (GetCaretTime). A cadence of 0 means 'no flash' -> set a long deadline (TickCount+60) and a no-flash flag, skip the draw. Otherwise carTime = TickCount + cadence, then TOGGLE: invert the caret rect, carOn ^= 1.
- SHOW: only if the record is active AND the selection is empty (selStart==selEnd, an insertion point); set carAct; if !carOn set carOn and draw.
- HIDE: if active; clear carAct; if carOn clear carOn and draw (erase by re-inverting).
- DRAW: position from selStart -> a zero-width rect (GetSelRect with H1==H2), adjust by the horizontal scroll offset, widen H2 by 1 pixel for the caret column, and invert via the optional caret hook (prim.hi.hilite_invert_hook).

## INVARIANTS
- The caret blinks ONLY when the record is active AND there is no selection range (insertion point). A range hides the caret.
- carTime is an ABSOLUTE deadline (TickCount + cadence), compared 32-bit; the pump is edge-not-level (toggles at most once per deadline crossing) so it is safe to call every idle.
- GetCaretTime==0 (user 'no flash' setting) must NOT busy-poll GetCaretTime; it pushes the deadline out 60 ticks and suppresses the toggle (the explicit 'no flash flag' path).
- DRAW must apply hScrollPos (AdjustSelRectH) so the caret tracks a scrolled field; the +1 on H2 reserves the caret's pixel column.
- Inversion is reversible: the same DrawCaret both shows and erases (XOR semantics) — carOn records which.

## EVIDENCE
LEIdle's 32-bit deadline compare, the GetCaretTime no-flash branch, the carOn XOR toggle, ShowCaret's CmpSel gate, DrawCaret's GetSelRect+AdjustSelRectH+inc H2.

## PROVENANCE
GS/OS 6.0.1 le.asm — Cheryl Ewy, David A. Lyons. (c) Apple 1986-1991. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; a C state machine on demand (carAct/carOn/carTime over a GetCaretTime cadence + an invert-rect hook).
