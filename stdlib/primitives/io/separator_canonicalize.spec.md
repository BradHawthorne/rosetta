# prim.io.separator_canonicalize — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.separator_canonicalize`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: A canonicalizing string-copy that appends one pathname component onto the end of an existing output string while normalizing every character in a single pass. Three transforms fuse into the copy: a precomputed high-bit mask (force bit-7 off, or pass through), an optional force-to-uppercase fold of ASCII `a-z`, and — the crux — a rewrite of every occurrence of the caller's ACTIVE separator to the one canonical separator (`$3A`, colon). All of it is steered by a single packed CONTROL word: bit 15 = force-uppercase flag, low byte = the active separator character (ASCII slash or colon). The output leads with a 2-byte length word the routine finalizes on exit. This is the delimiter-normalizing front-half of GS/OS pathname translation.

## ALGORITHM
Runs in 8-bit accumulator mode with two cursors: `Y` = current input offset (bounded by `in_end`), `X` = current output offset (bounded by `out_end`). Before the loop, `char_mask` is derived once from an fst_flags bit and held for the whole copy. Per character:
1. Bounds. If `Y >= in_end` the copy is complete → finalize length. If `X >= out_end` there is no room for another byte → this is FATAL, not returnable: the routine falls into `no_space`, which does `jsr s_sys_death` (a non-returning system death). The input simply does not fit the output space; there is no errcode to catch.
2. Fetch + mask. Load `[in_ptr]+Y`, `AND` it with the precomputed `char_mask` (`$7F` strips the high bit, `$FF` passes it), then advance `Y` (saved in `in_curr`).
3. Literal-canonical guard. If the masked char already equals the canonical separator (colon `$3A`), it is legal ONLY when the active separator (CONTROL low byte) is itself the colon; otherwise it is a syntax error. This blocks a stray colon from being smuggled through when the active delimiter is the slash.
4. Uppercase fold. If CONTROL bit 15 is set (tested via `bit <control+1`, the high byte) and the char is in `$61..$7A` (`a-z`), clear bit 5 (`AND #$DF`) to uppercase it; all other chars pass unchanged.
5. Separator canonicalize. If the char equals the active separator (CONTROL low byte, slash or colon), replace it with the canonical separator `$3A`. Every delimiter the caller used collapses to one value.
6. Store + advance. Write the result at `[out_ptr]+X`, increment `X`, restore `Y` from `in_curr`, loop.
On completion, return to 16-bit mode and write the output length word = `out_curr - 2` at `out_ptr`. The `char_mask` itself is built (~L7810) by shifting fst_flags bit 12 into the sign position, masking to `$80`, then `EOR #$FF` — yielding `$7F` when high-bit-strip is requested, else `$FF`.

## DATA MODEL
- CONTROL word (16-bit): bit 15 = force-uppercase flag (read from the high byte, `control+1`); low byte = the active separator character (must be ASCII slash `$2F` or colon `$3A`). One word carries both policy knobs.
- char_mask (byte): `$7F` or `$FF`, precomputed once from fst_flags; `AND`-ed against every input char to enforce high-bit policy uniformly.
- canonical separator `sep` = `$3A` (colon), an assembly-time constant — the single value every active separator is folded to.
- cursors: `Y` = in_curr (bound `in_end`), `X` = out_curr (bound `out_end`); `in_ptr` / `out_ptr` = 4-byte pointers; the output string leads with a 2-byte length word the routine finalizes.

## INVARIANTS
- ONE PACKED CONTROL WORD DRIVES BOTH TRANSFORMS: bit 15 selects the uppercase fold and the low byte names the active separator — no other state selects behavior, so the whole normalization is a single caller-supplied word. [channel: input (control) -> output (normalization)]
- THE ACTIVE SEPARATOR COLLAPSES TO ONE CANONICAL COLON: every occurrence of the caller's active separator (slash or colon) is rewritten to `$3A` during the copy, so downstream pathname logic sees exactly one delimiter value regardless of what the caller typed. [channel: output]
- A LITERAL CANONICAL COLON IS GUARDED, NOT BLINDLY PASSED: an input colon is accepted only when colon is also the active separator; otherwise it is a syntax error — this prevents smuggling the canonical delimiter in under a slash regime. [channel: input (control) -> errcode]
- HIGH-BIT MASK IS PRECOMPUTED ONCE, APPLIED EVERY CHAR: `char_mask` (`$7F`/`$FF`, derived from fst_flags before the loop) is `AND`-ed uniformly, so high-bit policy is a single precomputed constant rather than a per-character branch. [channel: internal]
- THE UPPERCASE FOLD IS ASCII-RANGE-GATED: only `$61..$7A` are folded (`AND #$DF`); the range guard leaves the canonical colon, the separators, and non-alpha bytes untouched. [channel: output]
- OUTPUT LENGTH IS THE TRAILING TRUTH, OVERFLOW IS FATAL: on completion the routine writes `out_curr-2` as the leading length word; `X` reaching `out_end` is NEITHER a silent truncation NOR a returnable error — it is a hard `jsr s_sys_death` (`no_space` label), a non-returning system death. The one and only returnable errcode from this routine is `$0040` bad_path_syntax (the illegal-literal-separator case). [channel: output / fatal]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `copy_xlate` proc (`copy_xlate proc` L8649; interface header L8577-8646). The per-char loop `next_char` (L8655) with the two bounds `cpy <in_end / bge done` and `cpx <out_end / bge no_space` (L8655-8661); the mask apply `lda [<in_ptr],y / and |char_mask` (L8665-8666); the literal-colon guard `cmp #sep / bne character_ok` then `is_sep cmp <control / beq store_character / bra syntax_error` (L8673-8677); the uppercase fold `character_ok bit <control+1 / bpl no_shift / cmp #$61 / blt no_shift / cmp #$7B / bge no_shift / and #$DF` (L8682-8688); the separator canonicalize `cmp <control / bne not_separator / lda #sep` (L8694-8696); store+advance `store_character txy / sta [<out_ptr],y / inx / ldy <in_curr` (L8701-8705); the normal-return length writeback `done rep #m16 ... txa / dec a / dec a / sta [<out_ptr] / ... clc / rts` (L8711-8723). The TWO exit tails: `no_space jsr >s_sys_death` (L8725) is the FATAL, non-returning overflow death — `s_sys_death proc` is documented "Output: None. Does not return to the caller." (L13374/13377); `syntax_error lda #$00 / xba / lda #bad_path_syntax / error_tail sec / rts` (L8727-8732) is the SOLE returnable errcode (`$0040`, c=1). Constant `sep equ $3A ;canonical separator character` (L868). The `char_mask` build from fst_flags bit 12 — `lda |fst_flags+1 / sta <control+1 / asl a` x3 / `and #$80` / `eor #$FF` / `sta |char_mask` (L7810-7818); `char_mask DC.B 00` storage (L4844). STALE-SOURCE CAVEAT: the interface header comment "All occurrences of the separator are translated to $80" (L8607) is STALE — the actual code writes `sep`=$3A (`lda #sep` L8696; `sep equ $3A` L868), not $80; trust the code, not the header. SCM.src is CR-terminated (classic Mac); anchors are by routine LABEL, with CR-split line indices given (verified against this file). (Recovered by the PASS-2 kernel DEPTH re-walk; source-label-verified.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, `copy_xlate`). Apple 1988-90. occ. 1 (NEW; the delimiter-normalizing pathname copy, recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06). Cross-refs: `pathname_parse` / `filename_judge` (pathname-handling siblings this feeds), `c1string_convert` / `gsos_to_pstring` (GS/OS string-format bridges in the same io family).
