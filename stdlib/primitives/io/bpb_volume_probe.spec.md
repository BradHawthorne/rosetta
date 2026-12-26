# prim.io.bpb_volume_probe — CANONICAL SPEC (FAT boot-signature recognition + BIOS-Parameter-Block mount)

**CANONICAL PRIMITIVE:** `prim.io.bpb_volume_probe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 MS-DOS FST `id_disk`/`build_vcr` (Greg Branche).
> Owned-redrawn. The FAT instance of the per-FST VOLUME-RECOGNITION contract: read block 0, prove it is THIS
> file system by a signature, copy its on-disk geometry record into a VCR, and DERIVE the runtime layout
> (root-dir block, data-start block, FAT width) from it. The structural complement of the generic device scan
> (`prim.io.device_probe`). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

**(1) RECOGNIZE (`id_disk`).** Read block 0 (the boot sector) through the device dispatcher (re-reading on a
disk-switched status). Accept the volume as FAT iff ALL hold: byte[0] is $EB or $E9 (an 8088 short/long jump,
the boot-code prologue); the word at $1FE is $AA55 (the boot signature); and bytes-per-sector at $0B equals
512. Any miss returns `unknown_vol` so GS/OS offers the block to the next FST — the FST is a polite
DECLINER, never a grabber.

**(2) COPY THE GEOMETRY RECORD (BPB).** The BIOS Parameter Block starts at offset $0B of the boot sector — a
fixed-layout record: {bytes/sector:w, sectors/cluster:b, reserved-sectors:w, FAT-count:b, root-entries:w,
total-sectors:w, media:b, sectors/FAT:w, sectors/track:w, heads:w, hidden-sectors:w}. It is copied byte-wise
into the MS-DOS-specific area of the VCR verbatim (the record is the persistent mount state).

**(3) DERIVE THE RUNTIME LAYOUT.** From the BPB compute the fields the FAT layer needs:
- root_dir_block = reserved_sectors + FAT_count * sectors_per_FAT (the root dir sits right after all the FATs);
- root_dir_size = root_entries / 16 (16 dir entries per 512-byte block);
- data_start = root_dir_block + root_dir_size (the first data cluster's block base for Cluster2Block);
- FAT_type (12 vs 16-bit): compute the cluster count (total_sectors / sectors_per_cluster) and pick 12-bit if
  <= 4087 clusters, else 16-bit — the WIDTH IS DERIVED FROM CAPACITY, never stored on disk (the FAT12/16
  boundary rule). free_blocks is initialized $FFFF = unknown (lazily counted on demand).

**(4) FIND OR SYNTHESIZE THE VOLUME NAME.** Scan the root directory for a volume-label entry (attribute bit
$08); if found, copy its 11-char name (trailing-space-trimmed) as the volume name. If NONE exists, SYNTHESIZE
one: checksum the whole FAT and format a decimal name `MSDOS#####` (Int2Dec of the checksum) so a label-less
disk still gets a stable unique name. Then find-or-allocate the VCR (kicking out a stale same-named VCR only
if it has no open files; on a duplicate with open files, return dup_volume or, under the change-path
fake-name flag, build a VCR under a fake name).

Finally read the entire FAT into the VCR's FAT_start area (so the cluster-chain layer runs against memory).

## DATA MODEL

- boot sector: byte[0] jump, word[$1FE]=$AA55, BPB@$0B.
- BPB record (tBiosParmBlock, 11 fields, ~$19 bytes); copied to `msdos_vcr` head.
- derived VCR fields: root_dir_block, root_dir_size, data_start, FAT_type, free_blocks($FFFF=unknown), FAT copy.
- the FAT12/16 boundary constant: 4087 clusters.

## INVARIANTS

- recognition requires ALL THREE of {jump-byte, $AA55, 512-byte-sectors}; a single signature is insufficient
  (a non-FAT disk can coincidentally have $AA55).
- the FST DECLINES (`unknown_vol`) on a miss — it must not claim a foreign volume.
- FAT12-vs-16 is DERIVED from cluster count (<=4087 => 12), never read; the wrong choice mis-walks every chain.
- root_dir_block / data_start are computed once at mount from {reserved, FAT_count, sectors/FAT, root_entries};
  these are the anchors Cluster2Block/find_file depend on.
- a label-less volume gets a SYNTHESIZED stable name (FAT-checksum decimal) so it is addressable + dedup-able.
- free_blocks is lazily $FFFF until first counted (a mount must be cheap; counting walks the whole FAT).

## EVIDENCE

The MS-DOS FST `id_disk`: the `cmp #$EB`/`cmp #$E9`, the `ldy #$1FE / cmp #$AA55`, the `ldy #$000B / cmp
#blk_size` triple gate returning `unknown_vol`. `build_vcr`: the byte-loop copying BPB@$0B into
bios_parm_block then into the VCR; `@multiply` computing root_dir_block = reserved + FAT_count*FAT_size; the
`lsr*4` root_dir_count/16; the `cmp #4088 / bcc @12_bit / inx` capacity->width derivation; data_start =
root_dir_block + root_dir_size; the `@no_label_found` FAT-checksum + Int2Dec($260B) `MSDOS#####` synthesis;
the find_vcr/alloc_vcr open-files-guarded VCR (re)build; the final FAT read into vcr.FAT_start.

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST (`id_disk`/`build_vcr`) — Greg Branche (GAB); CAE (fake-name dup
cleanup). (C) Apple 1987-1992. occ. 1. No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a recognize+parse+derive mount routine parameterized by {signature predicate, geometry-record
layout, derive-rules, name-source}. A removable-media mount reuses the shape per FST; the FAT12/16
derive-rule extends to FAT32 (a 4th capacity band + 32-bit width).
