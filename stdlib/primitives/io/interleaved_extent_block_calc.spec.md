# prim.io.interleaved_extent_block_calc -- CANONICAL SPEC (the CD-ROM interleaved-extent logical->physical block map)

**CANONICAL PRIMITIVE:** `prim.io.interleaved_extent_block_calc`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 High Sierra FST (`calc_open_block` + `read_next_block`,
> Bryan Atsatt). Owned-redrawn. ISO-9660 supports **interleaved** file extents: a file occupies runs of
> `interleave_size` contiguous blocks separated by `interleave_skip`-block gaps (another file's blocks). To
> map a logical block N of such a file to its physical block, this primitive does **gap arithmetic** -- and
> picks one of two strategies (a per-block advance loop vs a closed-form division) by a crossover threshold.

---

## ALGORITHM (language-neutral, owned-redrawn)

A file's data is laid out as: `interleave_size` real blocks, then `interleave_skip` foreign blocks, repeating.
Mapping logical block index L (within the file) to a physical block from `start_block`:

**Common prefix.** L = position / logical_block_size; the within-block mark = position mod block_size (a long
division, `prim.math.*` long_divide).

**Strategy select (the crossover).** If the file is **not interleaved** (`interleave_size == 0`) OR the
position is **at/above a crossover** (~174K, the constant $2b800) use the **closed-form** path; otherwise use
the **per-block loop** path. The crossover trades the loop's O(L) cost for the division's setup: small offsets
favor the loop (cheap, no division per gap), large offsets favor the closed form (one division regardless of L).

**Per-block loop (`loop_calc`).** Walk a counter from `start_block`, decrementing L each step; every
`interleave_size` real blocks, **skip ahead** by `interleave_skip` (resetting the run counter). When L hits
zero the counter holds the physical block. `interleave_size == 0` is encoded as a never-skip run length
($ffff) so the same loop handles the non-interleaved case.

**Closed form (`long_calc`).** gap_count = L / interleave_size; the physical block = start_block + L +
gap_count * interleave_skip (with the partial-run remainder resetting the next skip). Non-interleaved (size 0)
degenerates to start_block + L (skip_count = $ffff, no gaps added).

**`read_next_block` (the sequential streamer).** While reading a file in order, maintain a live `skip_count`
(init to interleave_size); each block read decrements it, and at zero the next block number jumps by
interleave_skip and the counter resets. Directories must NOT be interleaved (interleave_skip must be zero) --
a directory is read with the gap logic disabled.

## DATA MODEL

- `interleave_size` (contiguous run length), `interleave_skip` (gap length), `start_block`, `end_block`.
- `skip_count` -- the live run counter for the sequential streamer (init = interleave_size, $ffff if 0).
- the crossover constant ($2b800 ~ 174K) selecting loop-vs-closed-form.
- position / logical_block_size -> (logical block L, within-block mark) via long division.

## INVARIANTS

- **`interleave_size == 0` means non-interleaved**, encoded as a $ffff run so one loop body serves both.
- **Crossover strategy switch.** Below ~174K (and interleaved) use the per-block loop; at/above, or
  non-interleaved, use the closed-form division. (Source `crossover equ $2b800`; the comment "position >= 174k
  then branch to long_calc".) Both paths must compute the SAME physical block -- the split is purely cost.
- **Directories are never interleaved** -- `interleave_skip` must be zero for a directory read; the streamer
  relies on this.
- **The skip lands at a run boundary**, not mid-run: the counter resets to interleave_size after each skip,
  so the gap is added exactly once per `interleave_size` blocks.
- **Logical-block size may differ from transfer-block size** -- the map works in logical blocks; the device
  layer reconciles log vs trans block size (dated fixes 3/28-29/88).

## EVIDENCE

`calc_open_block`: long_divide position/log_blk_size -> log_block + open_mark; `cmp #^crossover`/`#<crossover`
to pick loop_calc vs long_calc; loop_calc decrements `dividend` (L), advances X:A block, `check_gap` decrements
`skip_count`, at gap adds `interleave_skip` and resets skip_count (=$ffff if size 0). long_calc:
gap_count = L/interleave_size, then start_block + L + gap arithmetic. `read_next_block` doc: interleave_size/
skip diagram, "for directories, interleave_skip must be zero". Distinct from `prim.io.extents_log2phys`
(HFS multi-extent, contiguous runs) and `prim.io.cluster_chain_fat` (linked clusters) -- this is the
gap-stride geometry of a single fixed-period interleaved extent.

## PROVENANCE

GS/OS 6.0.1 High Sierra FST (`calc_open_block`/`read_next_block`/`crossover`) -- Bryan Atsatt; interleave
fixes 4/29/88 + the crossover/log-vs-trans-size fixes. (C) Apple 1987-1992. No Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only (kernel candidate): a `logical_to_physical(L, start, size, skip)` with a crossover-selected loop /
closed-form + a sequential `skip_count` streamer. An ISO file read uses it; modern non-interleaved CDs
fall to the start_block + L degenerate path.
