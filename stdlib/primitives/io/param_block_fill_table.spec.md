# prim.io.param_block_fill_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.param_block_fill_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
GS/OS class-1 calls take a variable-length param block whose length is the caller-supplied pcount (the count of parameter WORDS the caller provided). An FST must fill exactly the parameters the caller asked for and no more. Instead of per-call hand-written stores, DOS 3.3 uses ONE data table per call describing every possible word slot, and a single generic fill_param routine: walk the table word-by-word; each table entry's top two bits are flags — bit14 (no_copy) means 'skip this slot' (e.g. a pathname pointer the caller owns, or a field this FST does not provide), bit15 (dec) means 'this word is the first word of a parameter, so decrement the pcount countdown'. The remaining bits are a signed offset (entry - g) identifying which FST-result global (in the global_params block: access, file_type, aux_type, eof, blocks_used, ...) to copy into this slot. The loop runs while the pcount countdown is non-zero, decrementing it only on dec-flagged words — so a caller with pcount=3 gets exactly its first 3 parameters filled and the loop STOPS, never writing past the supplied block; a pcount=12 caller of the same call gets all 12 from the same table. The result globals are pre-staged (a 'keep a copy in memory for fill_param' for the constants like stor_type/fst_id). This collapses N per-pcount marshalling variants of a call into ONE table + ONE engine.

## DATA MODEL
fill table: word[] one per param-block slot; entry bits {15:dec, 14:no_copy, 13..0: (sourceGlobal - g) signed offset}. global_params (the result staging block): g, dir_cnt, dos_type, os_type, access, aux_type, eof:long, blks_used, entry_num, stor_type(const), fst_id(const), null(const 0). Engine state: fill_tabl (ptr to the table), p_cnt (the live pcount countdown in X), the (param_blk_ptr),y store cursor (y = the slot byte offset, stepped +2 per word).

## INVARIANTS
- the loop is GATED by the live pcount countdown (dex on dec-flagged words; loop while non-zero) — it MUST NOT write past the caller-supplied param-block length (the class-1 bounds-safety rule).
- bit15 (dec) marks the FIRST word of each logical parameter so multi-word params (eof = 2 words) decrement the pcount exactly once.
- bit14 (no_copy) leaves the slot byte-for-byte untouched (pathname/option_list the FST must not clobber, or a field set to null).
- constant result fields (storage_type, fst_id) are kept as in-memory copies (dc.w) precisely so the same global-offset machinery can copy them — no special-casing of constants.
- a value of `null - g` writes the FST's zero global (explicitly clearing a field, e.g. resource-fork EOF/blocks the read-only DOS FST always zeros — the 2/19/92 Benaresh change).

## EVIDENCE
fill_param PROC (the asl-test-the-two-high-bits / php / bmi no_copy / lsr / tay / lda global_params,y / sta [param_blk_ptr],y / bcc loop / dex-on-carry loop); the no_copy/dec equates; the get_file_info0_f/get_file_info1_f/get_dir_entry*_f fill tables (with `access - g`, `eof+2 - g + dec` entries) and the global_params PROC in DOS.FST.storage with the 'keep a copy in memory for fill_param' constants. 2/19/92 Benaresh: resource fork fields zeroed via null-g entries.

## PROVENANCE
GS/OS 6.0.1 DOS 3.3 FST fill_param + the *_f fill tables + global_params — Monte Benaresh. (c)Apple 1988-1992. occ.1. MODE-S, owned-redrawn.

## SIGNATURE
a per-call FILL TABLE of word entries (one per param-block word slot) drives copying FST result globals into the caller's param block, gated by the LIVE pcount: each entry = {bit15 dec = this word starts a new parameter (decrement the pcount countdown), bit14 no_copy = leave this slot untouched, low bits = the offset (value - g) of the source global to copy}; the fill loop walks the table while the pcount countdown > 0, so a class-0 / short class-1 caller that supplied fewer params stops the copy at exactly the parameters it asked for — one table serves all pcounts of a call.
