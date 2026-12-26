# prim.io.bounded_stream_cursor — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.bounded_stream_cursor`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: The SCM input-string scanner — a peek/consume cursor over a bounded, in-memory buffer described by three fields {ptr: long base, curr: word offset, end: word limit}. One shared, bound-checked, masked read backs two entry points: `get_char` CONSUMES (read the current byte, then advance the cursor) and `look_at_char` PEEKS (read the current byte, leave the cursor where it is). Both never dereference past the exclusive `end` limit; both report exhaustion two ways at once — an ASCII-NUL return value and the processor carry flag. This is the primitive the SCM pathname/prefix parser walks strings through: one character of lookahead (`look_at_char`) plus a committing step (`get_char`), with over-read structurally impossible.

## ALGORITHM
Two entry points (both defined inside a single `get_char proc … end_proc` block) share one core read body. Both first select an 8-bit accumulator, then load the current offset into the index register (`ldy in_curr`) and compare it against the exclusive limit (`cpy in_end`). If the offset has reached or passed the limit (`bge`), control falls to the shared `return_null` tail: load ASCII NUL ($00) and return with carry SET — the cursor is left untouched. Otherwise the buffer is dereferenced with a bank-crossing long-indirect indexed load (`lda [in_ptr],y`), the byte is normalized through `char_mask` (`and char_mask`), and control returns with carry CLEAR. The two entries differ only in the tail before that return: `get_char` (consume) advances the cursor by one and writes it back (`iny` / `sty in_curr`); `look_at_char` (peek) omits that pair entirely, so `in_curr` is unchanged. The carry flag left behind by the `cpy` is the status channel — clear means a real character was returned, set means the read was beyond the buffer. No pointer arithmetic on the long base is performed; the word offset alone advances, so the buffer is addressed as `base + curr` on every read.

## DATA MODEL
- `in_ptr`: 24-bit long base pointer to the input string (the bank-crossing indirect-long base; never mutated by the scanner).
- `in_curr`: 16-bit word — offset of the current character within the string (the mutable cursor).
- `in_end`: 16-bit word — offset one past the last valid character (the EXCLUSIVE limit; `curr == end` already means "past end").
- `char_mask`: byte AND-mask applied to every returned character, normalizing each byte uniformly (e.g. high-bit strip) on both peek and consume.
- return: `A` = the masked character byte, or $00 (NUL sentinel) at/after end; carry = 0 (character returned) / 1 (attempt to read beyond string); `X`, `Y` trashed.

## INVARIANTS
- PEEK AND CONSUME ARE ONE BOUND-CHECKED, MASKED READ: `look_at_char` and `get_char` execute the identical `ldy curr / cpy end / bge null / lda [ptr],y / and char_mask`; consume additionally does `iny / sty curr`, peek does not — the only difference is whether the cursor advances. [channel: input (curr, end) -> output (char)]
- BOUND CHECK PRECEDES THE DEREFERENCE, NEVER FOLLOWS IT: the offset is compared to the exclusive limit BEFORE `lda [ptr],y`, so an exhausted buffer is never dereferenced — over-read is structurally impossible, not merely avoided after the fact. [channel: internal (safety)]
- NUL SENTINEL AND CARRY REDUNDANTLY SIGNAL END: at/after `end` the routine returns ASCII NUL WITH carry set; a real character returns WITH carry clear. Callers may test either the value or the flag; both always agree. [channel: output (status)]
- CONSUME ADVANCES ONLY ON A SUCCESSFUL READ: `in_curr` is incremented solely on the character-returned path; at the boundary the cursor is left unchanged, so repeated `get_char` calls at end are idempotent (they keep returning NUL from the same offset, never running away). [channel: internal (cursor state)]
- EVERY RETURNED BYTE IS MASKED IDENTICALLY: both peek and consume AND the fetched byte with `char_mask` before returning, so the normalization is uniform regardless of which entry read it. [channel: output (char)]
- THE LONG BASE IS IMMUTABLE; ONLY THE WORD OFFSET MOVES: `in_ptr` is never rewritten — advancement is `in_curr := in_curr + 1` — so the 24-bit bank-crossing base stays fixed and the addressable window is the word-offset range `[0, end)`. [channel: internal (addressing)]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `get_char` proc (~L8511, CR-split; the file is one CR-delimited physical line, hence the offset from the pass pointer): `longa off` then `ldy <in_curr` / `cpy <in_end` / `bge return_null`; the char path `return_char lda [<in_ptr],y` / `and |char_mask` / `iny` / `sty <in_curr` / `rts` (carry still clear from the `cpy`); the shared tail `return_null lda #$00` / `rts` (carry still set) at ~L8527. `look_at_char` (entry `entry look_at_char` at ~L8558, label at ~L8559) is a SECOND entry point of the SAME proc — get_char and look_at_char both live inside one `get_char proc … end_proc` block (~L8511–8574), with `entry return_null` (~L8512) and `entry look_at_char` (~L8558) exporting the extra entries. look_at_char runs the identical `ldy <in_curr` / `cpy <in_end` / `bge return_null` / `lda [<in_ptr],y` / `and |char_mask` and then its OWN `rts` (~L8570), but OMITS the `iny` / `sty <in_curr` pair — pure peek. Its exhaustion path (`bge return_null`) branches into get_char's shared `return_null` NUL+carry-set tail (~L8527, exported via `entry return_null`); only that tail is shared — the character-returned path has its own `rts`. The header comment blocks (~L8486-8508 for get_char, ~L8534-8556 for look_at_char) document the {in_ptr, in_curr, in_end} contract, the "offset one greater than last character" exclusive-end semantics, and the "0=character returned, 1=attempt to read beyond string" carry status. (Recovered by the PASS-2 kernel DEPTH re-walk; source-line-verified against SCM.src.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, `get_char` / `look_at_char`). Apple 1988-90. occ. 1 (NEW; the SCM input-string scanner's peek/consume cursor over a bounded {long base, word offset, word limit} buffer — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06). Cross-refs: the SCM character-classifier that consumes its output (the `not_colon` / `'@'` / `other_legal` class-code scanner just above it), and the broader SCM pathname/prefix parse machinery that drives the cursor.
