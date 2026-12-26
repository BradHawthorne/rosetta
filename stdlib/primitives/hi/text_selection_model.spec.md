# prim.hi.text_selection_model — CANONICAL SPEC (the selStart/selEnd selection-range algebra)

**TAGS:** {level: structural, form: spec-only}  DOMAIN: hi/

> MODE-S distillation of GS/OS 6.0.1 LineEdit selection helpers (le.asm). Owned-redrawn. The reusable ordered-pair selection algebra under every text editor: ordering, length, anchor-pointer, range clamp, insertion-vs-range test.

## ALGORITHM (language-neutral, owned-redrawn)
A selection is an ordered pair (selStart, selEnd) of character offsets into the buffer. Five total operations over the pair + the buffer length:
- COMPARE (CmpSel): set flags from selEnd vs selStart; Z => insertion point (empty), else a range; carry distinguishes orientation. Returns with the record-field index primed for the caller.
- SORT (SelSort): if selEnd < selStart, swap them so selStart<=selEnd (normalize before any range op). A drag may leave them reversed; SORT canonicalizes.
- LENGTH (CalcSelLen): selEnd - selStart (chars in the range; 0 => insertion point).
- START POINTER (CalcStartPtr): linePtr + selStart => an absolute pointer to the first selected char (the splice origin).
- CLAMP (CleanUpSel): re-establish 0 <= selStart <= selEnd <= length after an edit that may have shortened the buffer (selEnd = min(selEnd, length); selStart = min(selStart, selEnd)).
- SAVE-ANCHOR (SaveStartProc): copy selStart into the redraw cursor (DispStart) so ReDraw repaints from the edit origin.
Drags maintain a REVERSAL flag and a saved anchor (SaveStart/SaveEnd) so word-granular extension can flip direction (extend left vs right of the double-clicked word) without losing the seed word.

## INVARIANTS
- After SORT: selStart<=selEnd (a precondition of LENGTH, the splice loops, and HILITE).
- After CLAMP: 0<=selStart<=selEnd<=length (the rest-state invariant of prim.hi.lineedit_record; called at the end of InsertGuts).
- selStart==selEnd is the canonical INSERTION-POINT test (drives caret eligibility); selStart<selEnd is the RANGE test (drives hilite + delete-replaces-selection).
- The START POINTER is recomputed (never cached) after any buffer-length change, because the line handle may have moved (CalcStartPtr derives from the freshly-locked linePtr).
- A reversed drag must restore the original word's hilite when direction flips (the Reverse/RevFlag dance) — load-bearing for double-click-drag word selection.

## EVIDENCE
SelSort/CmpSel/CalcSelLen/CalcStartPtr/CleanUpSel/SaveStartProc + the LEClick OnLeft/OnRight/Reverse/RevFlag word-drag logic + LEKey arrow-key selection extension.

## PROVENANCE
GS/OS 6.0.1 le.asm — Cheryl Ewy, Steven Glass, David A. Lyons. (c) Apple 1986-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; a small C/asm helper set on demand (5 ops over a (start,end,len,ptr) tuple).
