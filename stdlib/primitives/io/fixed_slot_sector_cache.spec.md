# prim.io.fixed_slot_sector_cache — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.fixed_slot_sector_cache`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** A disk read-ahead cache that maps each SECTOR NUMBER to a
FIXED cache buffer slot, so residency check is O(1) by direct indexing (no search). When a read request arrives,
the card reads not just the target sector but caches every other sector it passes on the same track (a
whole-track read-ahead), each landing in its predetermined slot. `sect2Cndx[sector]` → cache index (1..N);
`bufrnums[index]` → the host-side buffer number (also the bank-select address / 2); `cachpgadr[bufnum]` → the
card-RAM page base. Residency is `InCache`: index by sector, then verify the slot's stored {unit, track
(cyl*2+side), sector} matches the request. A **post-reply caching state machine** (`Cstate`: b7=caching-off,
b6=request-already-replied) lets the card keep filling the cache AFTER it has already replied to the host with
the target sector — caching continues opportunistically until the next host command arrives or the track is
fully cached. Slots carry lock-out bits (`cachunit` b6=locked, $80=available) so some buffers can be reserved.

**DATA MODEL.** `sect2Cndx[18]` (sector→cache-index), `bufrnums[20]` (index→host-buffer#), `cachpgadr[28]`
(bufnum→card page), `cachunit`/`cachtrk`/`cachsect` (the per-slot {unit,track,sector} tags), `Cstate` (the
post-reply caching FSM), `sectrtbl` (per-sector want/found/done state during a track pass), `ramblk`/`cachndx`
(current allocation).

**INVARIANTS.**
- the sector→slot map is FIXED (a table, not a search) — residency is O(1); this is the speed reason the cache
  exists on a 1MHz device.
- a slot's identity is the {unit, track=cyl*2+side, sector} triple stored in the parallel tables; a hit
  requires ALL three to match.
- `bufrnums[index] / 2` is the host-side bank-select address — the cache index, the host buffer number, and the
  card RAM bank are bound by these tables (the `pseudorom_bank_window` consumer).
- post-reply caching (`Cstate` b6) continues only until a new host command arrives (`msg` non-negative) or the
  track is exhausted — opportunistic, never blocking the next request.
- a cache full of errors disables caching (`Cstate` b7 set after `Cerrcnt` underflow) — the cache degrades to
  direct reads rather than spinning.

**EVIDENCE.** CalcSubrs.aii `AllocCBuf`/`SetCBptrs`/`InCache`/`InBufr`/`CacheSCA`/`ClearCache`/`ClrCacheX`/
`FreeBuf` + the `cachpgadr`/`bufrnums`/`sect2Cndx` tables; ReadWriteBoot.aii `DoRead` (the `@cachread`/
`@noncache`/`@postReplyexit` post-reply caching loop + the `Cstate` b6/b7 logic). The ORIGINAL-8K-card obsolete
tables are commented out (the table sizes are the new-card instance).

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
