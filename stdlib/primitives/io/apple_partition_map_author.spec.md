# prim.io.apple_partition_map_author — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.apple_partition_map_author`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.apple_partition_map_author -- CANONICAL SPEC (the Apple-Partition-Map + Driver-Descriptor-Map WRITER/authoring engine)

**CANONICAL PRIMITIVE:** `prim.io.apple_partition_map_author`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Advanced Disk Utility (SetParts). Owned-redrawn.
> The WRITER twin of `prim.io.partition_map_build` (which READS an Apple Partition Map). Given a user's
> partition layout, AUTHOR the on-disk partition-map image (an entry per partition: the map itself, four
> driver partitions, the user volumes, an optional FREE remainder) with all fields in big-endian Mac byte
> order, plus a Driver Descriptor Map (block 0) carrying one boot-driver descriptor with a boot-code
> checksum, then lay both down via the GS/OS CONTROL set-partition-map + set-config calls. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. ACCOUNT the blocks: reserved = 1 (DDM) + mapSizeBlks (the partition map, here 64) + 4 x driverSizeBlks (four driver partitions, here 32 each); then add each user partition (its half-megabyte count x 1024 blocks, clamped to >= 1 block); blocksLeft = deviceBlocks - accounted. The total entry count = userParts + 1(map) + sysParts(=5: map + 4 drivers) + 1 FREE iff blocksLeft >= 1.
2. ALLOCATE the whole partition-map image (512 bytes x totalEntries) as ONE handle, zero it.
3. GENERIC-DEFAULT-FILL-ALL: for every entry set the signature ($4d50 = the backward big-endian $504d), the map-block-count (the entry total, byte-swapped), and a default not-bootable status ($37 swapped) -- then SPECIALIZE each kind. (Filling defaults first then overriding is the load-bearing shape: one pass seeds the invariant fields, later passes only touch the per-kind fields.)
4. fill the MAP entry (index 0): name 'Apple', type 'Apple_partition_map', physical start, block-count = mapSizeBlks (all SwapLong'd).
5. fill the 4 DRIVER entries: name 'Driver1'..'Driver4', type 'Apple_Driver', start, block-count = driverSizeBlks, and copy the processor-type string ('68000'/'65XXX') from a pointer table; advance the running partition start.
6. fill the USER entries: name = the user's partition name, type 'Apple_PRODOS', block-count = partSize x 1024 (and if blocksLeft < 0 AND this is the LAST user partition, TRIM it by adding the negative remainder -- the overrun is absorbed by the last partition, never the others), bootable status $3F.
7. fill the optional FREE entry (iff blocksLeft > 0): name 'Apple', type 'Apple_Free', block-count = blocksLeft.
8. copy redundant info: set each entry's data-count = its block-count (a layout redundancy the format requires).
9. DECISION: a single-user-partition device offers a HARD FORMAT (AlertWindow); a hard format issues CONTROL $8004 (format-device) and then asks about Mac compatibility -- only a Mac-compatible or non-hard-format path writes the partition map.
10. unlock every linked partition (CONTROL $F001 set-partition-status with the read/write-enable bitmap) walking the device forward-link chain (tolerating bad-param/offline).
11. WRITE the partition map: CONTROL 9 (set-partition-map) with the whole image.
12. AUTHOR the DDM (block 0): probe the device identity (SCSI MODE SENSE $801A -> if the ID string starts 'APPLE ' use the built-in Apple driver resID 1, else open a resource file and load a generic driver resID 2); load the boot-driver descriptor resource; fill the driver partition-map entry (index 1) with name 'Macintosh' [this name enables the boot checksum], bootable $7F, and the descriptor's boot-load/entry/size fields + a boot-code CHECKSUM (see boot_code_rotadd_cksum); build the DDM record (sbSig $4552 in Mac order, block size, block count, one driver descriptor {block, size-in-blocks, type=Mac(1)}); if the driver could not be loaded, write a DDM with ZERO driver descriptors (degrade gracefully). Lay it down via CONTROL $F000 (set-config: DDM ptr + driver-info ptr + driver-data ptr).
13. INITIALIZE each new partition: walk the forward-link chain, DoDeviceZero the first 8 blocks (kill any old format), D_Info for the device name, then GSOSFormat (or GSOSErase for a hard-format-without-Mac path) with the volume name + an editable-name/selectable-FST flag.

## DATA MODEL

- the Apple Partition Map record (pm/PartRec, 512 bytes, ALL big-endian Mac order): `{pmSig:W($504d), pmSigPad:W, pmMapBlkCount:L, pmPyPartStart:L, pmPartBlkCount:L, pmPartName:32, pmPartType:32, pmLgDataStart:L, pmDataCnt:L, pmPartStatus:L, pmLgBootStart:L, pmBootSize:L, pmBootLoad:L, pmBootLoad2:L, pmBootEntry:L, pmBootEntry2:L, pmBootCkSum:L, pmProcessor:16, pmBootSpecific:376}`.
- the Driver Descriptor Map (DDMRec, block 0, big-endian): `{sbSig:W($4552), sbBlockSize:W, sbBlkCount:L, sbDevType:W, sbDevID:W, sbData:L, sbDrvrCount:W, sbDDs:drvrDesc[61], sbUnused}` where drvrDesc = `{ddBlock:L, ddSize:W (blocks), ddType:W (1=Mac, $F=IIGS)}`.
- the boot-driver descriptor resource (bootDrvrDescRec): `{pmLgBootStart:L, pmBootSize:L, pmBootLoad:L, pmBootLoad2:L, pmBootEntry:L, pmBootEntry2:L, bootArg:128}`.
- the user layout (PartitionRec): `{partCount:W, partsInfo:[{partSize:L (half-megs), partName:str31}]}`.

## INVARIANTS

- EVERY on-disk field is authored in big-endian Mac byte order via byte_sex_field_swap -- the IIGS is little-endian, the APM/DDM format is Mac (a IIGS-authored map is read by a Mac); the signature is stored as $4d50 (the byte-swapped $504d).
- the entry count is exactly userParts + 1(map) + 4(drivers) + (1 FREE iff blocksLeft >= 1) -- the FREE remainder entry exists only if there is leftover space.
- generic defaults are filled for ALL entries FIRST (sig, map-block-count, default-not-bootable), then each kind is specialized -- the seed-then-override shape guarantees no entry is left with stale fields.
- a device overrun (blocksLeft < 0) is absorbed by TRIMMING the LAST user partition only (its block count += the negative remainder) -- the earlier partitions keep their requested size.
- the driver partition entry's name 'Macintosh' is what ENABLES boot-checksum verification (a magic-name contract, commented in the source) -- the name is semantic, not cosmetic.
- a partition must be UNLOCKED (CONTROL $F001 read/write-enable) before the map is rewritten; the unlock walks the whole forward-link device chain.
- the DDM is written with ZERO driver descriptors if the boot driver could not be loaded (the device is still partitioned, just not Mac-bootable -- additive degradation, not failure).
- each new partition's first 8 blocks are zeroed BEFORE the format (kill any prior file system so a half-written format cannot be mistaken for a valid volume).
- the redundant data-count field mirrors the block-count for every entry (a required format redundancy).
- the hard-format vs partition decision is user-gated (AlertWindow); a hard format destroys the map, a partition rewrites it -- the two paths are mutually exclusive per device.

## EVIDENCE

Guts.pii SetParts: `blocksCounted := 1 + pMapSizeBlks + (4 * drvrSizeBlks)` (the accounting), `totPartCount := partAddr^.partcount + 1 + sysPartCount` + the `IF blocksLeft < 1 THEN ... PRED` (the FREE-iff-remainder), `NewHandle(512 * totPartCount)` + ClearBuf, the `FOR i := 0 TO totPartCount-1 ... pmSig := $4D50 / pmMapBlkCount := SwapLong(totPartCount) / pmPartStatus := SwapLong($37)` generic-default loop, the map/driver/user/FREE specialize blocks with `SwapLong`/`StrToAry32`, the `IF (blocksLeft < 0) AND (i = partAddr^.partcount+4) THEN pmPartBlkCount := SwapLong((partSize)*1024 + blocksLeft)` trim, `pmDataCnt := pmPartBlkCount` redundancy, the `AlertWindow($0020,...,@hardFmtAlrt)` decision, the `CtlCode := $F001` unlock loop over `infoBlk.forwardLink`, `CtlCode := 9 set-partition-map`, the `statCode := $801A SCSI mode sense` + `Copy(theSCSIString.IDStr,1,6) = 'APPLE '` identity probe -> resID 1 vs OpenResourceFile/LoadResource resID 2, `pmPartname := StrToAry32('Macintosh')` (the checksum-enable name), `pmBootCkSum := SwapLong(DrvrCksum(...))`, the DDM build `sbSig := $5245` + `sbDDs[1]` + the `drvrErrF` zero-descriptor degrade, `CtlCode := $F000` set-config, and the per-partition `DoDeviceZero(dNum,true)` + `GSOSErase`/`GSOSFormat` loop. Globals.pii: the PartRec/DDMRec/drvrDesc/bootDrvrDescRec records verbatim.

## PROVENANCE

GS/OS 6.0.1 Advanced Disk Utility (Darryl Lovato 1988 -- the partition engine; Monte Benaresh 1990-92 -- the SCSI driver-partition + DDM + boot-checksum support). (C) Apple 1987-92. occ. 1; KEEP-BOTH cross-ref with partition_map_build (the reader twin); cross-leg = diskiigs APM/2mg. MODE-S; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: an `author_partition_map(device, layout) -> APM image + DDM` that accounts blocks, allocates + generic-default-fills the entry array, specializes map/driver/user/FREE entries with big-endian fields, authors the DDM with a boot-driver descriptor + checksum (or zero descriptors), and lays both down via the CONTROL set-partition-map/set-config device calls. functional-own (the on-disk APM/DDM format is FROZEN -- a Mac or a IIGS reading the authored disk must enumerate the partitions identically; the reader is partition_map_build).

---
