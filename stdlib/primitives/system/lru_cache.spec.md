# prim.system.lru_cache — CANONICAL SPEC (LRU disk-block cache: doubly-linked MRU/LRU list + bucket hash + deferred blocks)

**CANONICAL PRIMITIVE:** `prim.system.lru_cache`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Caching Manager. Owned-redrawn.

## ALGORITHM (language-neutral)

A fixed-budget cache of disk blocks keyed by (device, block#), serving 7 operations: init, add, find, delete-one, delete-by-volume/fst, flush-deferred, shutdown.

STRUCTURE: every cached block carries a header with forward/backward LRU links, a forward bucket link, and identity (vol/fst/block#/flags). The cache is a doubly-linked list with a HEAD (most-recently used) and TAIL (least-recently used). It is ALSO indexed by a 128-bucket hash: block# masked to its low 7 bits selects a bucket; each bucket heads a chain. FIND walks one bucket chain (fast).

LRU: on ADD or FIND-hit, the block is unlinked and re-linked at the head (MRU). When the budget (a running free-byte counter, NOT a pre-allocation) is exhausted, the TAIL (LRU) block is evicted.

DEFERRED (privileged) blocks: marked deferred so eviction skips them; FLUSH-DEFERRED writes them to disk in list order. Evicting a deferred dirty block that cannot be written warns the user the volume may be damaged.

BUDGET: cache size read from battery RAM (each tick = 32K; 0 -> 8K minimum). OUT-OF-MEMORY: the cache registers on the system OutOfMemory queue and, when called, shrinks and returns the new free count.

## DATA MODEL

- cache header (per block): {lru_fwd, lru_bwd, bucket_fwd, vol_id, fst, block#, flags(deferred/dirty), reserved}.
- head_vp / tail_vp: virtual pointers to MRU / LRU block.
- bucket table: 128 bucket virtual pointers; bucket = block# & $7F.
- free-byte counter: remaining cache budget. All links are VIRTUAL POINTERS (handle-like) so the memory manager may relocate blocks.

## INVARIANTS

- List + bucket coherence: every block is on EXACTLY one LRU list and one bucket chain; unlink updates BOTH (6/5/89 del_vol bucket-deref fix).
- MRU on touch; eviction always takes the tail.
- Deferred blocks never auto-evicted; flush-deferred is the only writer of deferred blocks.
- The free-byte counter is the budget truth, but a successful counter check does NOT guarantee a memory-manager allocation succeeds.
- del_vol with device=0 AND fst=0 deletes ALL non-deferred blocks (3/22/88 global-flush case).

## EVIDENCE

Distilled from the Cache Manager internal-notes block + the dated change log: the 128-bucket low-7-bit hash, the head/tail doubly-linked LRU, the deferred-block class, the 32K-tick battery-RAM budget, the OutOfMemory-queue registration (1/30/89), the bucket-deref del_vol fix (6/5/89).

## PROVENANCE

GS/OS 6.0.1 Caching Manager — Ray (Rowdy Yates) Chiang (original), Rob Turner (R.T., deref/del_vol), B.P.A, G.R.T (OutOfMemory queue), M.S.A, Mensch (reset_cache fix). (c) 1987-1989 Apple Computer, Inc. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only first: the deepest kernel data structure; an OWNED 65816 re-impl OR a card-side block cache on demand when the strangle reaches the I/O budget layer.

---
