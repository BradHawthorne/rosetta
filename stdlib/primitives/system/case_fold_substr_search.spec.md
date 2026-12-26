# prim.system.case_fold_substr_search — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.case_fold_substr_search`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A classic naive substring search tuned for in-place text-edit Find, resumable and optionally case-insensitive. (1) RESUME: the search starts at a caller offset into the text (so Find-Again continues past the last hit). (2) FOLD PREP: when case-insensitive, the needle is lowercased ONCE up front (in place) so the inner loop only folds the haystack. (3) SCAN: walk the haystack from offset to length; for each position fold the current haystack char (if A..Z, ora #$20) and compare to the needle's first char; on a first-char match, verify the rest of the needle BACKWARD (from its end down) with the same folding; a full match returns the position; a partial reverts to scanning the next position. (4) BOUND: the offset is compared (long) against the text length each step; reaching length returns not-found. (5) On found, the caller's offset var is updated to the match start. CompareC1In is the degenerate whole-string case-fold equality (lengths must match, then fold-compare every char).

## DATA MODEL
textPtr: base of the text buffer (offset added in). findStr: a pstring needle (the leading length byte skipped via +1). offset: long, in/out (resume point / match position). length: long, the haystack bound. Folding: A($41)..Z($5A) -> ora #$20 (to lowercase). Inner registers: Y as the needle index for the backward verify.

## INVARIANTS
- The needle is lowercased ONCE before the scan (case-insensitive) — folding it inside the inner loop would re-fold every comparison and is wasteful, but more importantly the in-place fold must happen exactly once or repeated Find-Again re-folds an already-folded buffer (harmless here but the once-only is the intent).
- Folding is A..Z -> +$20 only (the cmp #'A' / cmp #$5B band) — folding outside that range corrupts punctuation/high-ASCII.
- The offset bound is a LONG compare against length (high word then low) — a word-only compare caps searches at 64K and mis-finds in large docs.
- On a first-char match the full needle is verified BACKWARD; a forward-only first-char accept yields false positives.
- The in/out offset is updated to the MATCH START on success (so the caller can select [start, start+len]) and left at/over length on failure.
- CompareC1In first checks equal lengths (a length mismatch is an immediate not-equal) before the per-char fold compare.

## EVIDENCE
FindNext.asm FindNext PROC: resume via [CurrentOffset]+theText; pre-lowercase @Loop00 (cmp #$41/#$5B, ora #$20, sta back); @While long compare [CurrentOffset],y vs Length; @NonCaseComp/@CaseSensative fold + first-char match; @MatchFirst backward verify @MFLoop; FOUND/NOTFOUND set theResult + offset. CompareC1In: length cmp then @Loop fold-compare. Recognized as a UNIQUE search kernel.

## PROVENANCE
GS/OS 6.0.1 Teach FindNext.asm (FindNext/CompareC1In) — Apple. occ. 1.

## SIGNATURE
FindNext(textPtr, findStr:pstring, caseSensitive:bool, length:long, var offset:long) -> bool: pre-lowercase the find string when case-INsensitive; from offset, scan textPtr for the first char match (case-folding A..Z via ora #$20 when insensitive), then verify the full needle backward; advance offset to the match and return found, else offset hits length -> not found. Companion CompareC1In: case-fold equality of two C1 strings.
