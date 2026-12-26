# prim.system.keyed_record_linear_scan — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.keyed_record_linear_scan`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: The GS/OS kernel's associative-lookup primitive over a small fixed-stride record table — given a search KEY, return the byte offset of the record whose in-record key field matches. It is a reverse linear scan: it computes the base offset of the LAST record, then walks toward the front comparing the record's own key field (not the array index) until a hit or until the walk runs off the front. The canonical instance is `find_fst`, which maps an FST id to its slot in the 16-entry File-System-Translator table, but the shape is generic to any keyed record registry.

## ALGORITHM
The caller passes the search key in the accumulator; the routine pushes it once (`pha`) so the accumulator is free to hold each candidate key, and the pushed copy becomes the compare operand at `1,s`. It then forms the base offset of the LAST live record: load the live-record count, `dec` to the last index, and `asl` four times — because the record stride is a power of two (16 bytes), the (count-1)*stride offset is built by shifting, never by a multiply. The scan loop moves that offset into X, loads the key field of the record at `base+key_offset` (here `fst_tbl+id,x`, key at +12 inside the record), and compares it against the stashed search key at `1,s`. On equality it branches to the found path. On a miss it copies the offset back to A, `sec`, `sbc #stride` (subtract one record width), and `bcs` back to the loop. The subtraction is the whole loop machinery: it is simultaneously the pointer decrement AND the terminator — the moment it would step below record 0 the borrow clears carry and `bcs` falls through to the not-found path. Found returns the matching record's byte offset in A with carry CLEAR; exhaustion returns an error code (`invalid_fst_id`) with carry SET, after balancing the pushed key off the stack. The scan is O(n) over a tiny bounded table (max 16 entries) — chosen for simplicity over a sorted or hashed structure precisely because N is small and fixed.

## DATA MODEL
- record array: contiguous, fixed stride (16 bytes), base label (`fst_tbl`), up to a fixed max of N records (16).
- key field: a word at a fixed offset inside every record (`id` at +12); records need not be sorted and the key need not equal or track the array index.
- count: a separate word (`fst_count`) giving the number of currently-live records — the scan starts at (count-1)*stride, not at the table capacity.
- COUNT>=1 PRECONDITION: the base offset is formed as `dec a; asl a x4` on the count, so a zero count is unrepresentable — `dec` of 0 wraps to $FFFF and the four shifts yield a starting offset of $FFF0, sending the scan off the front of the table (an out-of-bounds read at `fst_tbl+12+$FFF0`, then ~4096 stride-decrement iterations before the `sbc` finally underflows). The routine is only correct for count>=1, which GS/OS structurally guarantees: the FST table is never empty (at least one File-System-Translator is always registered), so `find_fst` is never entered with `fst_count = 0`. A source-faithful implementation must reproduce this behavior, not guard against it.
- search key: passed in A on entry; parked on the stack (`1,s`) for the duration of the scan.
- result: A = byte offset of the matching record's base (a multiple of stride), carry CLEAR on hit; A = error code, carry SET on miss.

## INVARIANTS
- KEY-FIELD COMPARE, NOT INDEX: the scan matches on a field stored INSIDE each record, so lookup is associative and independent of position — ids may be arbitrary, unsorted, and unrelated to their slot number. [channel: input (key) -> output (offset)]
- STRIDE-DECREMENT IS ALSO THE LOOP TERMINATOR: the reverse walk subtracts one record stride per step; when it underflows below record 0 the borrow clears carry and `bcs` exits — a single `sbc` serves as both the pointer step and the end test, with no separate counter or bounds compare. [channel: internal]
- POWER-OF-TWO STRIDE → BASE BY SHIFTS: because the stride is a power of two (16), the base offset of the last record, (count-1)*stride, is built with repeated `asl` rather than a multiply. [channel: internal]
- KEY PARKED ON THE STACK SO A STAYS FREE: the search key is pushed once and compared in place via `cmp 1,s`, leaving the accumulator free to carry each loaded record key and the running offset. [channel: internal]
- CARRY IS THE FOUND/NOT-FOUND CHANNEL: a hit returns the record's byte offset in A with carry clear; exhaustion returns an error code with carry set — the caller branches on carry, and the pushed key is balanced off the stack on both exits. [channel: output (carry + A)]
- COUNT>=1 IS A PRECONDITION, NOT A GUARD: the loop derives its start from `(count-1)*stride` via `dec`/`asl` with no zero-count check, so it underflows (start offset $FFF0, OOB read, ~4096 iterations) if entered with count=0. Correctness holds only for count>=1; GS/OS structurally maintains a non-empty FST table (>=1 FST always registered), so the precondition always holds in practice and a source-faithful impl must NOT add an empty-table guard the original lacks. [channel: precondition]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `find_fst proc` (~L9102): the key is parked with `pha` (L9104); the last-record base is `lda |fst_count; dec a; asl a; asl a; asl a; asl a` = (count-1)*16 (L9106-9111); the scan is `loop tax; lda |fst_tbl+id,x; cmp 1,s; beq found` (L9113-9116); the stride-decrement terminator is `not_found txa; sec; sbc #entry_size; bcs loop` (L9117-9120); the miss exit is `pla; lda #invalid_fst_id; sec; rts` (L9122-9125) and the hit exit is `found pla; txa; clc; rts` (L9127-9130). Record layout: `id equ sys_entry+4` = the +12 key field, `s_flags equ id+2`, `entry_size equ s_flags+2` = 16-byte stride, `max_fsts equ 16` (L900-914); the table cells `fst_count`/`fst_tbl ds.b table_size` (L4653-4654, table_size = max_fsts*entry_size = 256). The bank-crossing entry `find_fst2 jsr find_fst; rtl` (L9134-9135) is the same scan reached from outside bank 0. (Recovered by the PASS-2 kernel DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, `find_fst`). Apple 1988-90. occ. 1 (NEW; the kernel's associative record lookup — a keyed reverse linear scan over a fixed-stride table where the key lives inside each record — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06). Cross-refs: `find_fst2` (the bank-crossing `jsl` shim over the same scan); the FST-table cells (`fst_count`, `fst_tbl`) it walks.
