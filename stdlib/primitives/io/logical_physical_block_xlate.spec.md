# prim.io.logical_physical_block_xlate -- CANONICAL SPEC (partition logical->physical block add + width-clamped length stuff)

**CANONICAL PRIMITIVE:** `prim.io.logical_physical_block_xlate`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 SCSI Main Driver finalize. Owned-redrawn.
> Convert a partition-relative (logical) block number to a physical one by adding the DIB's partition start
> block into the target command's big-endian block field, stashing the pre-add value for cache invalidation;
> and stuff a multi-byte transfer length into a variable-width command field, CLAMPING each byte band to its
> max so an over-large count saturates instead of overflowing. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

**Block translate** (only if the command has a block number AND this is not a partition-map call):
1. read the DIB's partition start block (dib.start_blk, stored big-endian high>>low).
2. read the command-packet-description table for this command group to get the block field's byte WIDTH and END offset.
3. add, byte by byte from the low (last) byte up, the start block into the command packet's block field (with carry chaining), STASHING each original packet byte into a `killer_blk` accumulator FIRST -- so the pre-translation logical block survives for cache invalidation (a write that may dirty cached blocks records where to kill them).
4. a final carry out of the high byte = block-number overflow -> bad-request error.

**Length stuff** (per the count disposition: none / bytes / blocks):
- if blocks: divide the byte count by the block size (exact-divide-or-fail) to get a block count.
- read the command-packet-description table for the length field's WIDTH and END offset.
- stuff the count low-to-high into the field, but CLAMP: before each higher byte band, if a still-higher byte is non-zero but the field is too narrow to hold it, replace the whole field with $FF..$FF (saturate) -- a too-large transfer is capped, not silently truncated to a wrong small value.
- the count is OR-ed into the field (composable with translation-table-placed bits).

## DATA MODEL

- dib.start_blk:L -- the partition's first physical block (big-endian).
- killer_blk:L -- the stashed pre-translation logical block (for cache kill).
- the command-packet-description table (cmd_ps_tbl, indexed by group*6): per-group {length-field width+end offset, block-field width+end offset}.
- the target block/length fields inside the command packet (variable width, big-endian, in the DIB).

## INVARIANTS

- partition-map calls and commands without a block number SKIP the translate (the offset add applies only to real data blocks).
- the add is big-endian, low-byte-first with carry chaining; a carry out of the high byte is a real overflow error (drvr_bad_req), not wrapped.
- the pre-add logical block is STASHED (killer_blk) before each byte is overwritten -- the cache layer needs the logical address a write touched.
- the length field SATURATES to $FF per band when the count exceeds the field width -- over-large is capped, never truncated to a misleading smaller value.
- both the block and length are OR-ed into the packet (so reserved/translation-table bits in those bytes survive).
- a zero block-request count exits with a no-data flag (overflow flag), NOT an error -- an empty transfer is valid.

## EVIDENCE

SCSI Main Driver finalize @block_num: `and #scsit_blk / beq @exit_blk1` (has-block gate), `bit |f_partition / bmi @exit_blk1` (partition-map skip), the start_blk read, the `short / ldy #<c_blk_len / lda (scsi_zp3),y / tax` (field width), the `lda [scsi_zp4],y / sta |killer_blk / adc |p_block_num+3 / sta [scsi_zp4],y` per-byte add+stash, `bcc @exit_blk2 / lda #drvr_bad_req` (overflow). @stuff_len: the `cpx #$03 / bge @count_ok / lda #$ff / stz ...` width-clamp ladder; @zero_cnt: `bit @overflow / clc` (the $4000 no-data flag). cmd_ps_tbl indexed by `cur_group * 6`.

## PROVENANCE

GS/OS 6.0.1 SCSI Main Driver (Matt Gulick 1988). (C) Apple 1988-93. occ. 1; cross-piece occ. = partitioned block drivers. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro pair `_AddPartitionOffset &packet,&fieldEnd,&width,&startBlk,&killer` (carry-chained big-endian add + stash) and `_StuffClampedLen &packet,&fieldEnd,&width,&count` (the saturating low-to-high stuff). Tests: a double-expansion + behavioral cases (offset add; overflow=bad_req; killer stash; a count wider than the field saturates to $FF; zero count = no-data).

---
