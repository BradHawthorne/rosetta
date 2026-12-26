# prim.system.control_keyed_recompute_cache — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.control_keyed_recompute_cache`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: A loop-carried memoization primitive — one expensive derived result is computed once and REUSED across successive iterations, recomputed only when a single control key changes from one iteration to the next. In the SCM's FST call/bounce loop the derived result is the set of translated pathnames for a file-system call, the iterations are successive File System Translators, and the control key is each FST descriptor's flags word: equal flags mean identical translation rules, so the already-translated pathnames are reused as-is; a flags mismatch invalidates the cache (frees the stale translation), rekeys, and retranslates. A per-key recompute cache, not a per-iteration one.

## ALGORITHM
A GS/OS call that carries a pathname may "bounce" from FST to FST until one accepts it. For each FST the pathname must be translated according to that FST's rules, which is the expensive step. The loop holds two carried pieces of state: a one-slot control-key cache (`fst_flags`) recording the flags of the FST whose translation currently lives in the pathname pointers, and the derived result itself (the translated pathnames in the `v_ptr` slots). A cursor (`curr_fst`, starting at `first_fst`, advancing by the FST-descriptor stride toward `last_fst`) walks the FST table. On the FIRST FST the loop seeds unconditionally: read the FST's flags word (`fst_tbl+s_flags,x`) into `fst_flags` and run the translation (`xlate`). On every LATER FST it reads that FST's flags and compares to the cached `fst_flags`: if they are EQUAL the translation rules are identical, the previously translated pathnames are still valid, and the loop branches directly to calling the FST (`call_the_fst`) — no retranslate, no allocation; if they DIFFER it overwrites `fst_flags` with the new key, releases the previously translated pathnames (`release_v_ptrs` deallocates the `v_ptr` virtual pointers and zeroes them), then retranslates. The first-vs-subsequent split (`cpx first_fst / bne`) guarantees the compare-and-skip test only runs once a valid cached result exists.

## DATA MODEL
- control key: `fst_flags` — a one-slot cache holding the flags word of the FST whose translation currently occupies the pathname pointers.
- cached derived result: the translated pathname(s), held in the virtual pointers `v_ptr1` / `v_ptr2`.
- per-iteration source key: `fst_tbl+s_flags,x` — the flags word inside each FST descriptor, indexed by the cursor.
- iteration cursor: `curr_fst` (current FST table offset), `first_fst` (offset of the first FST = seed sentinel), `last_fst` (end sentinel), stepping by the FST-descriptor stride.

## INVARIANTS
- REUSE IS KEYED SOLELY ON THE CONTROL WORD: the translated pathnames are reused iff the current FST's flags equal the cached flags; the key alone — not the FST's identity or position — decides reuse vs recompute. [channel: input (flags key) -> output (reuse vs recompute)]
- FIRST ITERATION SEEDS, NEVER TESTS: the first FST computes and stores the key unconditionally because no valid cache exists yet; only subsequent iterations run the compare-and-skip, so the memo can never be read before it is written. [channel: internal]
- KEY MISMATCH INVALIDATES BEFORE IT RECOMPUTES: a differing flags word first frees the previously translated pathnames (reclaims their storage and zeroes the pointers) and rekeys the cache, and only then retranslates — invalidation and recompute are one inseparable step, so no stale pathname buffer is ever leaked or double-used. [channel: side-effect (pathname storage lifecycle)]
- THE HIT PATH IS SIDE-EFFECT-FREE: on a key match the loop performs no translation and no allocate/free — it jumps straight to the FST call, so a run of equal-keyed FSTs costs one compare each and shares a single translation. [channel: output (throughput)]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `call_fsts` proc (L6944): cursor init `sta |curr_fst / sta |first_fst` (L6952-6953), end sentinel `last_fst` from `fst_count` (L6955-6960). Loop head `bounce`: `ldx |curr_fst / cpx |first_fst / bne not_first_fst` (L6966-6968) splits seed from test. Seed path `is_first_fst`: `lda |fst_tbl+s_flags,x / sta |fst_flags / bra xlate` (L6970-6972) — write the key unconditionally. Test path `not_first_fst`: `lda |fst_tbl+s_flags,x / cmp |fst_flags / beq call_the_fst` (skip retranslate) `/ sta |fst_flags` (rekey on miss) (L6973-6976). Invalidation `jsr release_v_ptrs` on the miss branch (L6978), whose proc `deallocate`s `v_ptr1`/`v_ptr2` and zeroes them (L4372-4393). Recompute `xlate` -> `xlate_script` (L6980, proc L1950). Hit target `call_the_fst` reaches `do_the_fst_call` (L7043). (Recovered by the PASS-2 kernel DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, `call_fsts`). Apple 1988-90. occ. 1 (NEW; the SCM's FST call/bounce loop reuses one pathname translation across equal-flagged FSTs, recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06). Cross-refs: `xlate_script` (the memoized translation step), `release_v_ptrs` (the cache-invalidation free).
