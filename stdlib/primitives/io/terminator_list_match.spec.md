# prim.io.terminator_list_match — CANONICAL SPEC (masked membership test over a client terminator list with an empty fallback)

**CANONICAL PRIMITIVE:** prim.io.terminator_list_match
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Console Driver terminator handling (make_term_ptr/get_term_parms/chk_term_lp). Owned-redrawn. A client supplies a list of 'stop' values guarded by a mask + a count; the reader, after each input value, tests membership (mask applied to both sides) and stops on a hit — with a graceful empty-list fallback. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

SETUP: the terminator list is a client handle (a vp). make_term_ptr derefs it; if the vp is NIL it points at a static EMPTY list (fake_list: mask=0, count=0) so the match path needs no special-case. get_term_parms then reads the header — word0 = the MASK, word1 = the COUNT — into term_mask/term_count, and advances term_ptr by 4 to the first list element.

MATCH (per input value): mask the input value (and term_mask) -> the comparand. If term_count==0, no terminators (the empty/fallback case). Else walk the list from the last element backward (dec/dec by word), each element masked `and #$D7FF` (strip the terminator-TYPE bit), comparing against the comparand; a match ENDS the read and reports the matched index (the exit_type). No match after the whole list -> continue reading.

## DATA MODEL

- the list: { mask:word, count:word, term[count]:word } in a client handle (vp).
- the empty fallback: a static {0,0}.
- term_mask / term_count (copied out); term_ptr (advanced to the element array).
- the per-value comparand = inputValue AND term_mask.

## INVARIANTS

- a NIL client list degrades to a static empty list — the match loop is uniform (no null special-case at the hot path).
- BOTH the input and each list element are masked before compare: term_mask normalizes the input; `and #$D7FF` strips the type bit from each terminator (so the same value can be flagged as a type without breaking the compare).
- the walk is backward (highest index first) and reports the matched INDEX as the exit code — index ordering is part of the contract (the client knows which terminator fired).
- count==0 short-circuits before any list access (no read of a possibly-absent array).

## EVIDENCE

make_fake_ptr points at fake_list {0,0} when term_vp is NIL. get_term_parms reads mask@0, count@2, adds 4 to term_ptr. read_x2's chk_term_lp: `lda [term_ptr],y; and #$D7FF; cmp dp_temp_2; beq term_exit; dey;dey;bpl` is the masked backward walk; term_count==0 -> skip. The RT fixes (27-jun-88 'not using the terminator list', 13-Feb-89 '255 terminator not used') confirm the masking + count edge were load-bearing.

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii) — Andy Stadler; Rob Turner (terminator-list fixes 1988-89); Apple 1985-88. occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) — ON DEMAND

asm/c: a terminator_list_match(value, list) -> matchedIndex|none, with the mask + empty fallback; consumed by field_input_editor and the raw console read.
