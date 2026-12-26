# prim.system.ramdisk_size_contract — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.ramdisk_size_contract`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Size the GS RAM disk (/RAM volume) and the GS/OS disk cache via battery-RAM cells, and ARM the resize-on-next-reboot semantics -- the CONFIG/PRODUCER face of the RAM disk whose CONSUMER is the RAM5/ram5 driver (borrowed_geometry_global). This is the lens's 'BRAM persistence + the resize-needs-reboot contract'.

## ALGORITHM
TWO co-located persistent sizes live in battery RAM, each measured in 32K CHUNKS: the RAM disk (min size BRAM $36, max size BRAM $37 -- written EQUAL so the firmware allocates a fixed-size disk) and the GS/OS disk cache (BRAM $81). (1) MAX SIZE IS DERIVED FROM INSTALLED MEMORY, not a constant: from TotalMem, max = ((TotalMem_in_KB - 256) / 32) clamped to 254 chunks (= ~7.9 MB; the -256 reserves 256 KB for the system, the /32 converts KB->32K chunks, $FE caps the field). (2) UNINITIALIZED-SENTINEL HEAL: a cell reading $FF (never set) is coerced to the smallest size (1 chunk = 32 KB) on read. (3) OVER-RANGE CLAMP: a stored size greater than the live max is clamped to max on read (so shrinking installed RAM never leaves an oversized request). (4) THE RESIZE-NEEDS-REBOOT CONTRACT: writing a new RAM-disk size into BRAM $36/$37 does NOT reallocate the live volume; the change takes effect only at the next boot when the firmware/RAM-disk driver reads the cells. On a ROM3 machine an explicit 'Resize after reset' flag (BRAM $54) ARMS the resize and is mirrored to a LIVE firmware power-up byte (>$E115FF) so the firmware samples it at power-up; on a ROM1 machine the arming control is removed entirely (see cdev_dynamic_rect occ-bump) and the size change is unconditional-at-next-boot. (5) DISPLAY: a size in 32K chunks is shifted left 5 (x32) to KB and formatted with Int2Dec into a fixed 5-char field with a 'K' suffix.

## DATA MODEL
BRAM $36 (ramdisk min size, 32K chunks), $37 (ramdisk max size, chunks; written == $36), $81 (cache size, chunks), $54 (resize-after-reset flag, ROM3 only), live byte >$E115FF (RAM-disk power-up byte). chunk unit = 32 KB (KB = chunks << 5). max = (((TotalMem >> 8) >> 2) - 256) >> 5, capped $FE(254). sentinel $FF -> 1. size 0 chunks => no RAM disk. _ReadBParam $0C03 / _WriteBParam $0B03 / _TotalMem $1E03. Consumer side reads CurDiskSize ($E11642) -- see borrowed_geometry_global.

## INVARIANTS
- 32K-CHUNK QUANTUM: sizes are integer 32 KB chunks; 0 chunks = no RAM disk is created (About text: 'If you set the RAM disk to zero K, no RAM disk is created'). [channel: record-layout (BRAM cell units)]
- MAX FOLLOWS INSTALLED MEMORY: the upper bound is computed from TotalMem (reserve 256 KB, /32 KB, cap 254), never a constant -- a memory upgrade raises the ceiling automatically. [channel: output (computed max)]
- UNINITIALIZED => SMALLEST, OVER-RANGE => CLAMP: a $FF cell reads as 1; a cell exceeding the live max is clamped to max -- the stored size is always coerced into {0} U [1..max] before use. [channel: output (coerced size)]
- RESIZE IS DEFERRED TO BOOT: changing the RAM-disk size only rewrites the BRAM cells; the live volume is NOT reallocated until the next reboot reads them (the resize-needs-reboot contract). [channel: side-effect (no live realloc)]
- RAM-DISK SIZE WRITTEN TO BOTH $36 AND $37: min and max are stored equal so the firmware allocates a fixed-size disk (grsE writes both). [channel: record-layout (paired cells)]
- ROM3 ARMS VIA $54 + LIVE $E115FF; ROM1 IS UNCONDITIONAL: the resize-after-reset flag + the live power-up byte exist only where the firmware supports live re-arming. [channel: HW-bus (>$E115FF) + side-effect]

## IMPROVEMENT
none

## EVIDENCE
RamDisk.aii grs ($36 ramdisk size, and #$ff, $ff->#1, clamp >max->max; grsE writes $36 THEN $37), gcs ($81 cache size, same $ff/clamp logic; gcsE writes $81), cms (max: lda l1+1 / lsr/lsr / sec sbc #256 / lsr x5 / cmp #$fe -> #$fe / sta max), drs/dcs (lda size / asl x5 (x32) / Int2Dec #5 / DrawOneCtl), hhm resize case (ldx #$54 jsr wbp THEN shortm / sta >$e115ff / longm 'set ram disk power up byte in memory'). RamDiskData.aii RamAbout TheText ('zero K, no RAM disk is created'; 'resize after next reset is enabled (ROM 3 only), the RAM disk will be resized the next time you boot'). ccc caches my_total_mem from _TotalMem.

## PROVENANCE
Michael V. Stein (orig 04/01/90), Darryl Lovato (rCDEVFlags author/v1.2), Monte Benaresh (Oct-91 mem-state + 320-mode). (C) Apple 1990-92. occ. 1. CONSUMER half = RAM5 driver borrowed_geometry_global (CurDiskSize global).
