# prim.io.partition_map_build -- CANONICAL SPEC (Apple Partition Map -> growable linked DIB-list factory)

**CANONICAL PRIMITIVE:** `prim.io.partition_map_build`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 SCSI driver startup/rebuild. Owned-redrawn.
> Given one physical block device, read its Apple Partition Map and build ONE DIB per usable partition into a
> growable, head/forward-linked list -- recycling freed DIB slots or allocating in tiers, classifying each
> partition by name, and relinking + post-installing the result. The volume-discovery + DIB-factory. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

For a rebuild (a media change) or a cold startup:
1. mark every DIB already linked to this physical device OFFLINE + SWITCHED + unlinked, and zero its partition offset (a partitioned disk reduced to a single volume must shed its extra DIBs).
2. read partition-map block 1 (read_pm_blk, blindly incrementing the block number each pass). chk_map validates the $504d signature (`Part_sig`, big-endian); a bad signature -> treat the whole device as a single non-partitioned volume (no_partition: issue READ CAPACITY, set the block count, mark online+switched). An audio-CD sense code ($63/$64/$84) also falls to single-volume.
3. else read MapBlkCnt partitions (clamped to max_partitions). For each: read its map block, then check_map_entry CLASSIFIES the partition by its 32-byte type string with a CASE-FOLD compare (`eor #'A'-'a'`): Apple_partition_map / Apple_Driver / Apple_Free / Apple_Scratch -> SKIP (carry set); Apple_ProDOS -> accept + set the overflow flag (the ProDOS bit); anything else -> accept as a generic volume.
4. for each ACCEPTED partition: fix_unit_1 (guarantee the first ProDOS partition is also unit 1), store the partition's block count + physical start (converting the map's big-endian fields to native), set online+switched, set read/write enables from the partition status (and, for removable media, a MODE SENSE write-protect override), and assign a unique unit number (the high 6 bits = partition index, p_mask_adder steps).
5. allocate DIBs on demand: find_empty walks the link for a free DIB (zero head-link, forward-link, and device number); if none, add_dib_ram allocates dibs_2_make (4) more, dibicise-copies the template into each, and relinks. dibicise_new_ram/dibicise_new_dib copy the last DIB into new RAM PRESERVING the memory handle + link pointers + DIB-extension pointer (so the freshly-built DIB inherits defaults but keeps its own identity).
6. set_link_ptrs threads the head/forward device links + the complementary head/forward POINTERS (the link is a device number; the pointer is the live address).
7. NEW DIBs are queued (add_dib_ptr) and do_post_install issues a single Device-Manager install_driver call for the batch; existing DIBs get a disk-switch.

## DATA MODEL

- the Apple Partition Map record (pm): `{Sig:W($504d), MapBlkCnt:L, PyPartStart:L, PartBlkCnt:L, PartName:32, PartType:32, ..., PartStatus:L}` -- all big-endian.
- the DIB extension (the SCSI DIB beyond the standard DIB): start_blk, head/forward pointers (live addresses, the complement of the link device-numbers), mem_dib_cnt, the MM handle, the SCSI command/manager structures.
- the growable DIB list: a linked list of $100-byte DIBs across one or more MM handles; find_empty/add_dib_ram grow it; freed DIBs (zeroed device number) are recycled.

## INVARIANTS

- the partition-map signature ($504d big-endian) gates partition handling; a miss = single non-partitioned volume (graceful, not an error).
- partition type classification is CASE-FOLD (`eor #'A'-'a'`) so 'Apple_ProDOS'/'apple_prodos' both match; the four reserved types (map/driver/free/scratch) are skipped, ProDOS sets the overflow/ProDOS bit.
- the partition count is clamped to max_partitions; a too-large map does not overrun the DIB pool.
- dibicise PRESERVES the MM handle + link pointers + extension pointer when copying the template (the new DIB inherits defaults but keeps its memory identity + place in the list).
- DIB allocation is tiered (4 at a time) with empty-slot recycling -- a media change reuses DIBs rather than churning the heap.
- the head/forward LINKS (device numbers) and the head/forward POINTERS (live addresses) are kept in sync -- the link survives compaction (number), the pointer is the fast path (address).
- new DIBs are batch-post-installed via one Device-Manager call; the rebuild flag's state is PRESERVED across the relink (the 6/12/89 MSG fix -- a nested relink must not clobber the outer rebuild mode).
- a reduced partition count marks the now-extra DIBs offline (a shrink is handled, not just a grow).

## EVIDENCE

SCSI Driver Mgmt rebld_dibs: the offline+switch+unlink sweep, `read_pm_blk` (blind block increment), `chk_map` (`pm.Sig cmp #Part_sig`), the audio-sense `$63/$64/$84` single-volume fall, the MapBlkCnt clamp to max_partitions, the per-entry `check_map_entry` with the `eor #'A'-'a'` case-fold against 'Apple_ProDOS'/'Apple_Driver'/'Apple_partition_map'/'Apple_Free'/'Apple_Scratch', `fix_unit_1`, the big-endian->native PartBlkCnt/PyPartStart xba conversions, the online+switch marks, the removable-media mode_sense2 write-protect override, the p_mask_adder unit numbering; find_empty (zero head/forward/devnum free test), add_dib_ram (dibs_2_make=4, the MSG rebuild-flag-preserve fix `lda |rebuild / pha ... pla / sta |rebuild`), dibicise_new_ram/dibicise_new_dib (move_info copy preserving handle/links/ext-ptr), set_link_ptrs, do_post_install (`jsl install_driver`). The pm RECORD in the equates.

## PROVENANCE

GS/OS 6.0.1 SCSI driver (Matt Gulick 1988; the 6/12/89 MSG rebuild-flag-preservation fix; DAL CD-300 audio-sense). (C) Apple 1988-93. No Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: an `enumerate_partitions(device) -> DIB-list` that reads the partition map, classifies (case-fold) + clamps, and grows/recycles a linked DIB list via the MM + dibicise template-copy. A volume-discovery layer re-uses the partition-map model + the tiered-recycle DIB factory. functional-own (the on-disk partition format + the DIB contract are frozen -- existing volumes must still enumerate identically).
