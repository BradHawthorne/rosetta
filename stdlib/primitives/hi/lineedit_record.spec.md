# prim.hi.lineedit_record — CANONICAL SPEC (the single-line editable-text record model)

**TAGS:** {level: structural, form: spec-only}  DOMAIN: hi/

> MODE-S distillation of GS/OS 6.0.1 LineEdit (LineEditEquates.asm leRec block + le.asm field usage). Owned-redrawn; offsets re-derived. The DATA MODEL the LineEdit engine + its CDEF operate on; the ADR-0007 un-skinnable-hole text surface.

## ALGORITHM / DATA MODEL (language-neutral, owned-redrawn)
A line-edit record is a relocatable heap handle whose FIRST field is the handle of the editable text buffer, so dereferencing the record handle's first long yields the line handle (a deliberate aliasing used by LEGetTextHand). Canonical owned field model (offsets re-derived):
```
lineHandle  (long@0)  handle to the char buffer (MUST be field 0 — the record's first deref == the text)
length      (word)     current char count of the line
maxLength   (word)     clamp ceiling (<= MaxChars=256; bit15 of the maxLen NEW param was the old password flag)
destRect    (8)        the text layout rect (may be wider than the view -> horizontal scroll)
viewRect    (8)        the visible clip rect (text clipped to here; destRect insets it)
port        (long)     the GrafPort editing happens in
lineHite    (word)     full line advance (ascent+descent+leading)
baseHite    (word)     baseline offset within the line
selStart    (word)     selection/insertion anchor (char offset)
selEnd      (word)     selection/insertion active end (char offset)
actFlg      (word)     record active (target) flag
carAct      (word)     caret-active flag
carOn       (word)     caret currently drawn (XOR-toggled)
carTime     (long)     next caret-blink deadline (absolute TickCount)
hiliteHook  (long)     OPTIONAL client override for selection inversion (0 = use InvertRect)
caretHook   (long)     OPTIONAL client override for caret inversion (0 = use InvertRect)
just        (word)     justification: 0=left (only mode that scrolls), <0=right, >0=center
pwChar      (word)     password mask glyph (0 = not a password; default $D7 hollow diamond)
hScrollPos  (word)     current horizontal scroll offset in pixels (left-justify only)
```
recSize = hScrollPos+2. A separate per-toolset WAP zero page holds the in-progress editing temporaries (TempPtr1/2, StartPtr, DispStart/DispEnd, WordStart/WordEnd, SelRect, ClickLoc/ClickTime/DoubleClick, RevFlag, MaxScrollPos, DestWidth, ScrapHandle, ScrapLength) — these are NOT in the record; they are the active-edit scratch shared by all LE controls.

## INVARIANTS
- lineHandle is FIELD 0: the record handle's first dereferenced long IS the text handle (LEGetTextHand returns [recPtr] directly; LENew stores the line handle there before any other field). A re-impl may NOT move it.
- length <= maxLength <= MaxChars (256). maxLength is clamped at LENew (and #$7FFF then min vs MaxChars).
- 0 <= selStart <= selEnd <= length at rest (CleanUpSel re-establishes this after every edit; SelSort orders a raw pair before use).
- selStart==selEnd => an INSERTION POINT (caret eligible); selStart<selEnd => a SELECTION RANGE (no caret; hilited).
- destRect width 0 => the field NEVER scrolls (the AppleWorks-GS-1.1 graphics-text-item compatibility special case — load-bearing, do not regress).
- pwChar==0 means plaintext; pwChar==$FFFF in the TEMPLATE means 'explicitly not a password' (the 6.0.1 DAL disambiguation); any other value is the live mask glyph.
- hScrollPos applies ONLY when just==0 (left). Right/center never scroll; they re-center destRect instead (SpecialJust).
- hiliteHook/caretHook==0 => the engine uses _InvertRect; nonzero => a client RTL hook is invoked (see prim.hi.hilite_invert_hook).

## EVIDENCE
The leRec equate block (offset chain leLineHandle..leHScrollPos), LENew zero-then-populate, LEGetTextHand returning [recPtr], CleanUpSel/SelSort/CmpSel selection clamps, ComputeMaxScrollPos destWidth==0 guard, the 11-Mar-91/22-Jan-92/23-Mar-92 DAL change-log entries adding hScrollPos/pwChar/keyMask.

## PROVENANCE
GS/OS 6.0.1 LineEdit LineEditEquates.asm + le.asm — Cheryl Ewy, Harry Yee, Steven Glass, David A. Lyons, Steve Stephenson. (c) Apple 1986-1993. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; a C/pascal record interface on demand. Pairs with prim.hi.lineedit_cdef and prim.hi.text_selection_model.
