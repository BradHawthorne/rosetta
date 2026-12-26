# prim.io.block_cache_coherent_io — CANONICAL SPEC (cache-coherent block read/write loop with deferred write-back)

**CANONICAL PRIMITIVE:** `prim.io.block_cache_coherent_io`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (the read/write do_read/do_write
> loops over the GS/OS block cache). Owned-redrawn. The driver's contract with the GS/OS Caching Manager:
> consult the cache, fill on miss, write through or defer. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Block I/O is mediated by the system block cache via four SYSTEM SERVICE entries
(`cache_find_blk`/`cache_add_blk`, with the driver's own `buff_to_cache`/`cache_to_buff` movers). The per-block
loop:

- **READ:** if `drvr_fst_num` high-bit is set (force device access) OR the block isn't cached, read from the
  device. On a cache MISS where caching is enabled, read device->buffer, then request a cache block
  (cache_add_blk) and copy buffer->cache. On a cache HIT, copy cache->buffer and re-validate disk-switched
  status (c2_dev_stat) before trusting the cached data.
- **WRITE:** if the block is cached, update the cache (buff_to_cache). If in DEFERRED mode (drvr_cache high
  bit), DON'T write through — leave the dirty block in cache. Otherwise write through to the device
  (do_sp_writeblk). On a cache miss with caching enabled, add the block.
- **iterate:** next_blk_ptr advances drvr_blk_num + drvr_buf_ptr by one block size and bumps drvr_tran_cnt;
  carry set when tran_cnt >= req_cnt ends the loop.

The movers (buff_to_cache/cache_to_buff) are thin wrappers over the GS/OS `move_info` system block-move with
src-inc/dst-inc flags.

## DATA MODEL

drvr_cache (cache-enable + deferred-mode high bit), drvr_cach_ptr (the granted cache block), drvr_buf_ptr,
drvr_blk_num/size, drvr_tran_cnt/req_cnt, drvr_fst_num (force-device-access high bit); the cache_find_blk /
cache_add_blk system service entries.

## INVARIANTS

- a cache HIT is re-validated against disk-switched status before the cached data is trusted (a switched disk
  invalidates the cache).
- DEFERRED writes stay in cache (no device write) until a flush — the high bit of drvr_cache is the deferred
  flag.
- a forced device access (drvr_fst_num high bit) bypasses the cache entirely (FST direct I/O).
- on a cache-add failure the I/O still completes to the buffer (the cache is best-effort, never required).
- next_blk_ptr is the single advance point; the loop ends exactly when tran_cnt >= req_cnt (carry).
- the movers go through the system move_info (one shared block-mover), not a private copy loop.

## EVIDENCE

do_read/do_write/wr_cache + cache_find_blk/cache_add_blk calls in AD3.5.read/AD3.5.cmds; buff_to_cache/
cache_to_buff/next_blk_ptr in AD3.5.drivsubs/AD3.5.read. Dated: 05-Jun-88 RBM (the block-size validation gate).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver cache loop — RBM (original 6/88), JOA (4.x). The cache is the GS/OS Caching
Manager (lru_cache, Ray Chiang/Rob Turner). (C) Apple 1988-1991. occ. 1 in this piece. MODE-S; no Apple code
copied.

## IMPL (LAYER 2) — ON DEMAND

c: a `block_io<Dev>` loop harness parameterized by the device read/write + the cache service entries; the
hit-revalidate / deferred-write / best-effort-add policy is the reusable contract. Pairs with
prim.system.lru_cache (the CONSUMER side of the cache).


---
