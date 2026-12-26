# prim.io.mfm_range_table_divide -- CANONICAL SPEC (structural / spec-only)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** Map a flat block number -> (cylinder, side, sector) for a FIXED-geometry MFM disk (1440K =
18 sectors/track, 160 tracks, always double-sided) using a **range-table + repeated-subtract divide** that
caps the subtract loop. A 16-entry `BlkRangeTbl` (multiples of 180 = blocks per 10-track group) is scanned
for the largest entry <= block#; the remainder is then reduced by repeated `SBC #18` (<=10 iterations, bounded
by the 5-cylinder group) counting whole tracks from the group's `TrkOriginTbl` base; the final track->cylinder
is one LSR (side = the shifted-out bit, $00/$80) and the leftover is the 0-based sector. This is the
DISTINCT-FROM-GCR geometry map: the captured `block_geometry_map` (`BlkMap`/`TrackSect`/`CYLSECT`) is the
GCR **zone-variable** (`12 - cyl/16` sectors/track) path and EXPLICITLY notes "GCR only / 800K"; the MFM
path is fixed-18 and never had a spec. **DATA MODEL.** BlkRangeTbl[17] (0,180,360,...,180.16,-1), TrkOriginTbl
[17] (0,10,20,...,150,-1), AD1440KSectors=18. **INVARIANTS.** - fixed 18 sectors/track, always double-sided,
sectors 0-based in this map (re-based to 1 only when writing the MFM address field); - the range table caps
the subtract loop at <=9 (call-time bound). **EVIDENCE.** mfmBlkMap + BlkRangeTbl + TrkOriginTbl
(subroutines.aii).

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy.
