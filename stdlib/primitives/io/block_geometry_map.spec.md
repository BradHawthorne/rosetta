# prim.io.block_geometry_map — CANONICAL SPEC (logical-block -> cyl/track/sector with zone-bit variable sectors)

**CANONICAL PRIMITIVE:** `prim.io.block_geometry_map`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (BlkMap/TrackSect/CYLSECT).
> Owned-redrawn. Converts a flat block number into physical (cylinder, track, sector, side) on a ZONE-BIT-
> RECORDED 800K disk where the sectors-per-track VARIES by radius. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A 3.5" 800K GCR disk uses Constant-Linear-Velocity (CLV) recording: outer cylinders hold MORE sectors than
inner ones. There is no single divisor from block# to (track,sector). The map is therefore a TABLE-GUESS +
CORRECTION-LOOP:

1. **guess:** block# div 64 indexes two parallel tables (`TRACKTAB[25]`, `SECTAB[25]`) giving the track and
   base-sector for the start of that 64-block band; the low 6 bits of block# are added back as the in-band
   sector offset.
2. **sectors-per-track:** `CYLSECT(cyl)` returns the sector count for a cylinder by SPEED CLASS:
   `class = cyl div 16` (0..4), and `sectors = 12 - class` (12,11,10,9,8 — the five CLV zones). This is the
   zone-bit-recording law made arithmetic.
3. **correction:** while the accumulated sector >= sectors-on-this-track, subtract that track's sector count and
   advance one track (`@20` loop) — this carries the offset across the variable-width track boundary.
4. **side split:** the resulting "track" is `cylinder*2 + side`; one LSR puts cyl in place and side into carry
   (side = $00 or $80).

The inverse / setup (`Setup_ReadTrk`) maps the begin and end block numbers to (track,sector) pairs and computes
trk_ctr / begin_sect / tail_cnt for the scatter reader.

## DATA MODEL

TRACKTAB[25], SECTAB[25] (the band->track/base-sector guess tables for 800K double-sided), `class` (speed
group 0..4), `curnsect` (sectors on the current track), `cyl`/`track`/`sector`/`side` outputs.

## INVARIANTS

- sectors-per-track is NOT constant: `12 - (cyl div 16)` gives the 5 CLV zones (12..8). This law is the heart of
  the map.
- the map is guess(table) + correct(subtract-and-carry across variable track widths) — a single divisor cannot
  work on a CLV disk.
- track = cyl*2 + side; the side bit is the LSB of the physical track number.
- the tables are sized for 800K double-sided ONLY (BlkChk must have validated the block is in range first).
- max time for TrackSect is bounded (~16us @ 2MHz) — it is on the per-sector hot path.

## EVIDENCE

BLKMAP/TRACKSECT/CYLSECT + TRACKTAB/SECTAB in AD3.5.read; Setup_ReadTrk feeds the scatter reader. The
`12-class` zone law and the 25-entry tables are explicit.

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver BlkMap — JOA (27-Feb-89, with the multi-block read). (C) Apple 1989-1991.
occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm/c: a `_block_to_chs` routine parameterized by the band tables + the zone law; reusable for any CLV/ZBR
geometry (the table+correction shape generalizes; the constants are the 800K instance).


---
