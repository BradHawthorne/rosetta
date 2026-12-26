# prim.hi.gap_buffer_edit — CANONICAL SPEC (in-place text splice: insert / delete / replace-selection)

**TAGS:** {level: kernel, form: spec-only}  DOMAIN: hi/

> MODE-S distillation of GS/OS 6.0.1 LineEdit InsertGuts/DeleteGuts/PasteGuts. Owned-redrawn. The single-buffer text-editing splice: how a selection range is replaced/inserted/deleted with length clamping and overflow trimming. Composes prim.system.blockmove (the byte moves) but the splice algebra + clamp policy is the primitive.

## ALGORITHM (language-neutral, owned-redrawn)
All three operate on a fixed-capacity char buffer with (length, maxLength, selStart, selEnd, startPtr=linePtr+selStart):
- DELETE: selLen = selEnd-selStart; if 0 done. movLen = length-selEnd (tail after selection); shift the tail left over the selection ([startPtr+selLen] -> [startPtr]); set selEnd=selStart; length -= selLen.
- INSERT (insLen chars at selStart): clamp at maxLength: if selStart>=maxLength refuse; if selStart+insLen-1 > maxLength, trim insLen to maxLength-selStart and set length=selStart; if length+insLen-1 > maxLength, trim length by the overflow so no char is pushed past capacity. Open a gap: move the tail (length-selStart chars) RIGHT by insLen ([startPtr] -> [startPtr+insLen]). Copy insLen chars into the gap. Adjust length, selStart, selEnd by insLen. CleanUpSel (re-clamp the selection).
- REPLACE (PasteGuts, replace selection with insLen chars): n=min(selLen,insLen) chars overwrite the selection head in place, advancing selStart by n. remainder = insLen-selLen: if <0 (selection longer than replacement) DELETE the leftover selection; if >0 (replacement longer) INSERT the remaining chars; if 0 done. selEnd=selStart at the end (collapse to an insertion point after the paste).
All byte moves are word-at-a-time with a single 8-bit tail byte when the count is odd (sep #$30 / one byte / rep #$30).

## INVARIANTS
- No char is ever written past maxLength: INSERT trims insLen AND may trim length so the gap-open never overruns capacity (the two-stage overflow clamp — load-bearing; a missed clamp corrupts adjacent heap).
- DELETE/INSERT preserve the invariant 0<=selStart<=selEnd<=length (DELETE collapses selEnd to selStart; INSERT calls CleanUpSel).
- REPLACE collapses the selection to an insertion point (selEnd=selStart) — a paste leaves the caret after the inserted text.
- The odd-length tail byte must be moved in 8-bit mode (the word loop handles count-1 then one byte) — a pure word loop would over/under-copy by a byte.
- The gap is opened tail-first (move from high to low addresses when shifting right) so source and destination ranges do not clobber on overlap.

## EVIDENCE
InsertGuts's MaxLength/Overflow two-stage clamp, the MoveLoop/InsLoop odd-tail sep#$30 handling, PasteGuts's min(selLen,insLen)+remainder DELETE/INSERT dispatch, DeleteGuts's tail-shift.

## PROVENANCE
GS/OS 6.0.1 le.asm — Cheryl Ewy, Steven Glass. (c) Apple 1986-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; an asm/C splice on demand; composes prim.system.blockmove for the bulk moves, adds the clamp policy + odd-tail handling.
