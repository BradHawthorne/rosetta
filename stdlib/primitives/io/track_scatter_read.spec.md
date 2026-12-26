# prim.io.track_scatter_read — CANONICAL SPEC (whole-track scatter read with want/found table + retry ladder)

**CANONICAL PRIMITIVE:** `prim.io.track_scatter_read`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (Read_tracks + the multi-block read
> path). Owned-redrawn. Reads a multi-block request by reading WHOLE TRACKS as the disk spins past, placing each
> sector wherever it lands, instead of seeking to each block in order. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Seeking to and waiting for each block in turn wastes most of a revolution. The scatter reader instead reads a
sector AS IT ARRIVES under the head and drops it into the right buffer slot:

1. **WANT/FOUND table:** a per-sector byte array states, for the current track, each sector's status:
   `$80`=want-this (read ASAP), `$00`=already-read, `$40`=don't-want (outside the request on a partial track).
   The table is rebuilt per track (full tracks want everything; the first/last track want only a sub-range via
   begin_sect/tail_cnt).
2. **read loop:** read an ADDRESS field (which sector just passed). If we WANT it ($80) and it matches the
   expected cylinder+side, DIRECT-READ its data field straight into the destination page computed from its
   sector number (`base + (sector-begin_sect)*2`), then mark it $00. If we don't want it / already have it, skip
   and read the next address — no wasted revolution.
3. **convergence:** decrement a found counter; when all wanted sectors on the track are read, advance to the next
   track (one seek) and rebuild the table. block_ctr counts down the whole request across tracks.
4. **retry ladder (nested counters):** SEEKRET (re-seeks per track, default 2), ADRSRET (address-field reads per
   track before giving up, = curnsect*2+1), and a per-sector "1 retry" (2 revolutions). A mis-seek rewrites
   cur_cyl (self-heal, see stepper_seek). Exhausting a counter -> drvr_io_error, and the caller FALLS BACK to
   the slow one-block-at-a-time path (the scatter read is an optimization, never the only path).

## DATA MODEL

want_fnd_tbl[18] (per-sector status), trk_ctr/block_ctr/read_ctr/found_ctr/tail_cnt/begin_sect (the loop
counters), SEEKRET/ADRSRET (retry counters), basepgbk/basesave (buffer page-base bookkeeping), SECTINFO (the
just-read address field).

## INVARIANTS

- a sector is read WHEN IT ARRIVES, not when its turn comes — the want/found table decouples physical order from
  logical order (the core latency win).
- the table's 3-state encoding ($80/$00/$40) lets one BIT test (BVS/BPL on the table byte) classify want/have/
  skip in the hot loop.
- a mis-seek self-heals (rewrite cur_cyl to found cylinder) so the next track's seek is correct.
- the retry ladder is strictly nested (sector < address-field < seek) and ALWAYS terminates in a fall-back to
  the slow path — the fast path is never load-bearing for correctness.
- multi-block scatter is gated to 800K disks, contiguous fast-RAM buffers (FastBufr), >=5 blocks, and
  cache-disabled requests; otherwise the slow path runs.

## EVIDENCE

Read_tracks + multi_blkrd in AD3.5.read; want_fnd_tbl in AD3.5.data. Dated: 24-Jan-92 GAB (the read-past-EOV
request-count clamp + carry fix), 24-Mar-89 JOA (the per-cylinder IRQ window in the seek it drives).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver Read_tracks — JOA (27-Feb-89 original multi-block), GAB (the EOV clamp 1/92).
(C) Apple 1989-1992. occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a `_scatter_read` skeleton parameterized by the address-read + data-read + geometry primitives; the
want/found-table + as-it-arrives placement + nested-retry-then-fallback is the reusable orchestration.


---
