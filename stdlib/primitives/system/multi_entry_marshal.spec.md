# prim.system.multi_entry_marshal — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.multi_entry_marshal`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

A toolbox operation that accreted variants over releases (Get / GetFile2 / PGetFile / PGetFile2 / MultiGet2 / PMultiGet2 — old-style, new-style, custom-dialog 'patched', and multi-select, in every combination) presents one logical body behind many ABI front doors. Each front door: (1) save caller context (phd; tcd to OUR DP; phb; phk; plb to OUR bank); (2) seed a flags word that encodes the variant (OldStyleFlag / PatchedFlag / MultiFileMode / Size info) — the body later branches on these bits instead of on which entry was taken; (3) copy the variant's stack parameters (each variant's DefineStack assigns different offsets to the SAME logical params: ReplyPtr, TypeList, FilterProc, Prompt, optional DilgHook/DilgPtr/ItemDraw, WhereX/Y) into ONE canonical direct-page variable set; (4) record the variant's stack byte-count in a `stacksize` DP var so the SINGLE shared exit can strip exactly the right number of input bytes regardless of which door was entered; (5) `brl common`. The body runs once, unaware of the entry. This is the additive-compatibility shape: a NEW variant is a new front door + a new flag bit + a new stack-strip count; the body is never forked.

## DATA MODEL

Inputs: per-variant stack frame (DefineStack/DSect-relative offsets). Canonical state: a fixed set of DP longs/words (ReplyPtr, TypeList/OrigName union, FilterProcPtr/OrigNamePtr union, DilgHook, DialogTemplatePtr, PromptPtr+PromptVerb, IconHookPtr, WhereX, WhereY) + FGetPutFlag (the variant-encoding bitfield) + stacksize (word). Note the UNION reuse: TypeList==OrigName, FilterProcPtr==OrigNamePtr — Get-only and Put-only params share DP slots because they are never both live.

## INVARIANTS

- Every front door MUST land the SAME logical parameter in the SAME canonical DP slot before brl common — a missed copy is a silent wrong-param bug (the body has no idea which door ran).
- stacksize MUST equal the variant's actual input-byte count (= DummyPC-10 per DefineStack) or the shared exit strips the wrong number of bytes and corrupts the caller's stack.
- The variant flags (OldStyleFlag d0, PatchedFlag d14, Size320Flag d15, PutFlag d16/d15-in-word, MultiFileMode d1) are the ONLY thing distinguishing behavior in the body — they are frozen-additive (new bits added at the top, never re-used), so an old caller's flags decode identically forever.
- The save sequence (phd/tcd/phb/phk/plb) is the standard toolbox-callee context-establish; the exit (ToStrip with ydx-counted strip) is its mirror. They must bracket exactly.
- Union DP slots (TypeList/OrigName) are only safe because the flags guarantee mutual exclusion (a Get never reads OrigName); the invariant is 'a slot is live for exactly one variant family'.

## EVIDENCE

sf.asm SFGet PROC: 6 entry labels (SFGetFile2/SFGetFile/SFPGetFile2/SFPGetFile/SFMultiGet2/SFPMultiGet2), each with its own DSect 10 stack definition, all converging at `brl common`. SFPutFile2 has the parallel Put set. The `stacksize` var + `lda #SGStack2 / sta stacksize` per door, stripped once at Main_Exit via ToStrip. Recognized as a NEW structural idiom because call_dispatch routes by call-number into disjoint handlers, whereas this MERGES disjoint ABIs into one handler — the inverse direction. Cross-checked: this is the same shape the Window/Control/Menu managers use for old-vs-new toolcall pairs, so occ. will rise.

## PROVENANCE

GS/OS 6.0.1 StdFile sf.asm (SFGet/SFPutFile2 entry cluster, reset_vars, common/common2) — DAL, Harry Yee, SS, Mensch. occ. 1 (expect cross-subsystem merges in reconcile).

---
