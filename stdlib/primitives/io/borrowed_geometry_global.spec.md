# prim.io.borrowed_geometry_global -- CANONICAL SPEC (structural / spec-only)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

> prim.io.borrowed_geometry_global -- inherit DIB geometry + identity from a foreign-toolset shared global (the survive-across-handoff contract)

## ALGORITHM (language-neutral)
A loaded driver that REPLACES a firmware-generated driver for the same device must present the SAME geometry + the SAME unit number, or the device dispatcher will not retire the generated driver (a duplicate device). Rather than re-probe media, it READS the owning toolset's internal storage: (a) FixBlockCount = CurDiskSize-global >> 1 (the RAM-disk size in 512-byte blocks); (b) FixUnitNum = find the SmartPort RamUnit-global value's position in the SP ReMap table (1..4) and write that index as the DIB unitNum -- so it matches the generated driver and the dispatcher kills the generated one; (c) leave the toolset's DiskHandles/FormatFlag globals UNTOUCHED on shutdown, so the next owner (ProDOS-8) inherits the identical RAM disk. The driver thus borrows BOTH geometry and identity from a global it does not own.

## DATA MODEL
foreign globals at fixed addresses: CurDiskSize, DiskHandles (the handle-array base, the media), FormatFlag, RamUnit (the generated unit#), ReMap (the SP unit remap table); the driver's own DIB fields it fills (BlockCount, UnitNum).

## INVARIANTS
- geometry (block count) is computed from the foreign size global, never from a media read -- a memory-mapped disk has no media to probe.
- the DIB unit number MUST equal the generated driver's unit (found via the ReMap table) or the device dispatcher will not retire the generated driver -> two devices for one disk.
- the foreign globals (DiskHandles/FormatFlag) are SHARED state, not owned: shutdown must NOT free or zero them, so P8 keeps the disk (the whole reason the driver exists).
- a brk $cf (should-never-happen) guards the FixUnitNum search failing to find RamUnit in ReMap -- a coherence assert on the borrowed identity.
- 8-Mar-93 SS bulletproofing: re-read the size global at startup to trap a resized disk on a ROM1 that hasn't allocated all handles yet (the borrowed geometry can be STALE -- validate it).

## EVIDENCE
FixBlockCount (CurDiskSize+1 lsr -> BlockCount). FixUnitNum (RamUnit -> linear search ReMap-1,x for 1..4 -> UnitNum; brk $cf on miss). The $E1xxxx equates block (RamUnit $E10FBC / ReMap $E10FC0 / CurDiskSize $E11642 / DiskHandles $E11646 / FormatFlag $E1164A). The header comment: 'so when GS/OS is shut down, P8 has the same RAM disk'. Shutdown only clears AreWeHere -- never the globals.

## PROVENANCE
RAM5 driver -- Matt Deatherage (1990-92), Dave Lyons (DAL), Steve Stephenson (SS), J.C.Mourey (JCM); Apple 1990-93. Owned-redrawn; no Apple code copied. (occ. 1)
