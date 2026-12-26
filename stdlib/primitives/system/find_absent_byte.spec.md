# prim.system.find_absent_byte — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.find_absent_byte`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: Choose a collision-free sentinel/separator byte for a buffer. Given a byte buffer, scan candidate values in ascending order and return the FIRST value in $01..$FF that appears nowhere in the buffer — the smallest byte guaranteed not to collide with any content byte. Used to pick an unambiguous delimiter before text substitution/parsing: the caller can then re-write its old separator to this fresh value knowing it cannot appear inside the data. If every value $01..$FF is present (no free byte), it degrades gracefully to the buffer's first byte, leaving the separator effectively unchanged. $00 is excluded from the candidate search; only the buffer[0] fallback could ever return it, and for the real old-separator input (buffer[0] is the existing separator) that byte is never $00.

## ALGORITHM
The input is a handle to a byte buffer, passed on the stack. The routine borrows the stack as its direct page (`tsc / tcd`) so it can hold a working pointer and read the handle plus its length as frame-local slots. It queries the buffer length ONCE via `_GetHandleSize` and dereferences the handle ONCE into a working pointer (`@thePtr`); no Memory Manager call occurs inside the search, so that pointer stays valid for the whole scan (the buffer must not move).

Candidate byte values are tried in ascending order starting at `$01` (Ctrl-A); `$00` is never a candidate. For each candidate the buffer is scanned from the LAST byte (index `length-1`) down toward index `0`, comparing the 8-bit candidate against each buffer byte. On the first collision the candidate is abandoned and the next value is tried (`inc a`). If the whole buffer is exhausted with no collision (the reverse index underflows past `0`, `dey / bpl @keepLooking` falling through), that candidate is absent from the buffer and is accepted.

Candidates ascend `$01,$02,…,$FF`. When the candidate is `$FF`, `inc a` wraps it to `$00`, the `bne @tryCharA` fails, and control falls into the exhaustion path: it loads the buffer's first byte (`lda [<@thePtr]`, the current/old separator) as a graceful "no free value exists" fallback. The accepted value is masked to a byte (`and #$00ff`), the stack frame is torn down, the caller's direct page is restored, and the result is delivered in `<theNewSeparator`.

## DATA MODEL
- input: a handle (on the stack) to a contiguous byte buffer; length from `_GetHandleSize`. The buffer is treated as raw bytes `[0 .. length-1]` — there is no length-prefix skipping, so byte 0 is part of the scanned content.
- `@thePtr`: the once-dereferenced 24-bit pointer to the buffer bytes, held as a stack-frame local (DP aliased onto the stack).
- candidate `c`: an 8-bit value walked `$01 → $FF`; `$00` excluded by construction.
- `Y`: the reverse scan index (`length-1` down to `0`; underflow to `$FFFF` = a clean, collision-free pass).
- output: `<theNewSeparator` = the smallest byte value in `[$01,$FF]` absent from the buffer, else `buffer[0]` (the fallback).

## INVARIANTS
- CANDIDATE DOMAIN IS $01..$FF, $00 EXCLUDED: the search seeds at `lda #1` and terminates on the `$FF → $00` wrap, so $00 is never a *candidate*. The exclusion is scoped to the search only — the exhaustion fallback returns `buffer[0]` verbatim (`lda [<@thePtr]`), a value the code does not prove non-zero (though for the real old-separator input it is never $00). [channel: internal]
- LOWEST-ABSENT-VALUE WINS (first-fit ascending): candidates ascend from `$01` and the FIRST value found absent is returned, so the result is deterministically the smallest unused byte. [channel: output]
- ACCEPTANCE REQUIRES A FULL CLEAN SCAN (reverse-indexed): a candidate is accepted only after the ENTIRE buffer is scanned with no collision — the reverse index runs `length-1 → 0` and must underflow (`dey / bpl @keepLooking`, then `bra @foundIt`); any single match (`beq @tryNextChar`) rejects the candidate outright. [channel: internal]
- RESULT IS PROVABLY ABSENT FROM THE BUFFER (success path): the returned byte appears nowhere in `[0..length-1]`; this is the collision-free property downstream parsing depends on to use the value as an unambiguous delimiter. [channel: side-effect]
- EXHAUSTION FALLBACK = BUFFER[0], UNCHANGED: if every value `$01..$FF` collides, the routine returns the buffer's first byte (`lda [<@thePtr]`, the existing separator), so the caller's subsequent replace pass becomes a self-map no-op instead of a failure — a total function, never an error. [channel: side-effect]
- HANDLE DEREFERENCED ONCE, NO MM CALLS IN THE LOOP: the pointer is captured up-front and reused across all (up to 255 × N) compares; because nothing inside the scan can move the block, the cached pointer stays valid for the whole search. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
WindMgr/NewCalls.asm `FindUniqueCharacter` proc (self-described "input = handle on stack; out=<theNewSeparator", header "some character not present anywhere in the string"): borrows the stack as DP (`tsc / tcd`) with frame equates `@thePtr` / `@theString`; `_GetHandleSize` for the length; the single up-front handle deref into `@thePtr` (`ldy #2 / lda [<@theString],y ...`); candidate seed `lda #1` ("start trying with Ctrl-A"); the per-candidate reverse scan `@keepLooking cmp [<@thePtr],y / beq @tryNextChar / dey / bpl @keepLooking / bra @foundIt`; the advance-and-wrap `@tryNextChar inc a / bne @tryCharA`; the exhaustion fallback `lda [<@thePtr]` ("if no unique characters, return unchanged"); `@foundIt` mask `and #$00ff` and `sta <theNewSeparator`. Consumer: the AlertWindow substitution-compile path — `_CompileText` then `jsr FindUniqueCharacter  ;input = handle on stack; out=<theNewSeparator`, followed by the `@replace` loop that rewrites the old first-byte separator to `<theNewSeparator` so the delimiter cannot collide with content. Slot `theNewSeparator equ diskInsertFlag+2 ;added 8-May-91 DAL`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against the `FindUniqueCharacter` and `@keepLooking` labels.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr/NewCalls.asm, `FindUniqueCharacter`). Apple 1988-92 (the separator machinery is dated 8-May-91 DAL in-source). occ. 1 (NEW; the collision-free-delimiter chooser used by AlertWindow's substitution-string compiler — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass did not capture this leaf). Cross-refs: consumer = AlertWindow / `_CompileText` substitution pass (the `@replace` old→new separator rewrite); sibling to the `system/` structural utilities.
