# prim.hi.word_boundary_scan — CANONICAL SPEC (bidirectional whitespace word-boundary scan)

**TAGS:** {level: kernel, form: spec-only}  DOMAIN: hi/

> MODE-S distillation of GS/OS 6.0.1 LineEdit FindWord. Owned-redrawn. Given a char offset in a buffer, find the [wordStart, wordEnd) span of the word it lies in, by scanning outward over non-separator chars and stopping at separators.

## ALGORITHM (language-neutral, owned-redrawn)
A 'separator' is any char < $21 (space or control). From the seed offset: scan LEFT while chars are non-separators (and not before the buffer start); the boundary+1 is wordStart. Scan RIGHT while chars are non-separators (and not past length); that offset is wordEnd. The result [wordStart, wordEnd) is the maximal run of non-separator chars containing the seed. A seed on a separator collapses to a zero/short span at that boundary.

## INVARIANTS
- Separator test is char < $21 (controls + space) — chars $21..$FF are word chars (the masked-to-byte comparison; hi byte ignored).
- The left scan stops at buffer start (offset < 0 guard); the right scan stops at length (>= xLength guard) — no out-of-bounds read.
- wordStart is the offset AFTER the separator to the left (the run's first char); wordEnd is the offset OF the separator to the right (half-open, exclusive end) — consistent with the selection model's [start,end) convention.
- Double-click selects [wordStart,wordEnd); a drag past it extends word-granularly (LEClick OnLeft/OnRight) using this span as the seed.

## EVIDENCE
FindWord's LSpaces/LChars left scan, RChars/RSpaces right scan, the #$21 separator threshold, the bmi/cpy bounds guards, the WordStart/WordEnd outputs feeding LEClick double-click word selection.

## PROVENANCE
GS/OS 6.0.1 le.asm — Cheryl Ewy. (c) Apple 1986-1988. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; a small scan on demand (bidirectional run over a separator predicate).
