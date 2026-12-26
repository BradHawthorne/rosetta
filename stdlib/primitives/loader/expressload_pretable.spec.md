# prim.loader.expressload_pretable — CANONICAL SPEC (ExpressLoad HET fast-load: pre-tabulated headers + handle writeback)

**CANONICAL PRIMITIVE:** `prim.loader.expressload_pretable`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `loader/`

> MODE-S source-input distillation of the GS/OS 6.0.1 ExpressLoad. Owned-redrawn. Additive fallback to the base loader.

## ALGORITHM (language-neutral)

ExpressLoad accelerates application load by front-loading the per-segment bookkeeping the System Loader would otherwise compute by scanning every segment header. The load file's FIRST segment is a special '~ExpressLoad' segment whose LCONST body is a Handle-Entry-Table: a header (reserved RefNum, the offset to the pathname, and SegCount) followed by parallel arrays — HET_Entry[] (one per real segment: its file offset, a flags word, and a slot for the runtime segment Handle), a SegConversion[] integer array (maps the file's segment numbers to load order), and a pre-digested SegHeader[] (the fixed header fields lifted out so the loader needn't re-parse each one). On load, ExpressLoad reads this table once, asks the Memory Manager for each segment's block, stores the returned handle back into the HET_Entry, and uses the flags word (in-memory / static / jump-table / purgeable) to decide what to load now vs. on demand — replacing the loader's segment-by-segment header walk with a single table read. It COMPLEMENTS (does not replace) the System Loader: the relocation core (`prim.loader.omf_reloc_patch`) is still used.

## DATA MODEL

ExpressloadSeg: RefNum(W), PathnameOffset(W), SegCount(W), then HET_Entry[] {SegOffset(W), SegFlags(W), SegHandle(L)}, then SegConversion[] (W), then SegHeader[]. SegFlags bits: 15=in-memory, 2=static, 1=jump-table, 0=purgeable. In: the load file (seg 0 = ~ExpressLoad). Out: every segment allocated + its runtime handle stored back; app run-ready without a per-header scan.

## INVARIANTS

- ExpressLoad is ADDITIVE — a non-ExpressLoad file falls back to the ordinary loader (incompatible_err $11F1 only inside the express path; the loader still loads the file).
- the runtime segment HANDLE is written BACK into the HET_Entry — the table is both the static plan AND the live handle registry.
- SegFlags bit-15 (in-memory) gates lazy loading: a segment may be tabulated but not resident until first referenced.
- the ExpressSeg handle must not be lost (ExpressSegLost $11F2).

## EVIDENCE

Loader.Equates ExpressloadSeg/HET_Entry Records + SegFlags bit equates + the express error codes ($11F0..$11F2); ExpressLoad.src header (Rob Turner, 'complement the System Loader; not replace it').

## PROVENANCE

GS/OS 6.0.1 ExpressLoad, ExpressLoad.src + Loader.Equates — Rob Turner. (c) Apple 1988-1990. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c (cciigs) on demand.

---
