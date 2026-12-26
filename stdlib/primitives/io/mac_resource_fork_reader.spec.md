# prim.io.mac_resource_fork_reader — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.mac_resource_fork_reader`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Parse a Macintosh resource fork (a foreign big-endian format) read-only, one resource at a time, WITHOUT keeping the map resident (memory-frugal: re-reads the map per call). (1) Open the file's resource fork (ResNum=1). (2) Read the 16-byte ResourceHeader (offsets+lengths of the data and map areas) and LONG-SWAP all four (Mac is big-endian, IIgs little-endian). (3) Seek to the map, read the 28-byte map header, INT-SWAP its attr/offTypeList/offNameList. (4) Walk the TYPE LIST (8-byte {type:long, count:word, offset:word} entries) reading up to 32 entries (256 bytes) per disk read, comparing each entry's 4-char type to the requested type; on match, byte-swap the matched entry's count/offset. (5) From the matched type's ref-list offset, walk the REF LIST (12-byte {id:word, nameOff:word, attr:byte, dataOff:3 bytes, reserved} entries) up to 16 per read, matching the requested resource ID. (6) The matched ref's 3-byte data-offset (relative to the data area) gives the resource: seek there, read the 4-byte length, allocate a handle of that size, read the bytes. (7) Close the fork (always — the map is not cached). Multi-byte fields are normalized at the point of use via the LongSwap/IntSwap/LongSwapXY macros (xba + word juggle).

## DATA MODEL
ResourceHeader {OffsetToRezData, OffsetToRezMap, LengthOfRezData, LengthOfRezMap : long}. ResourceMapHeader {16 unused; 4 reserved; 2 fileRef; ResourceFileAttr:word; OffsetToTypeList:word; OffsetToNameList:word}. ResourceTypeItem {TypeItemType:long; TypeItemNum:word (count-1); TypeItemOffset:word}. ResourceRefList {ItemID:word; ItemNameOffset:word; ItemAttributes:byte; ItemDataOffset:3 bytes; reserved:long}. All from Inside Mac vol 1; all big-endian on disk.

## INVARIANTS
- EVERY multi-byte field read from disk is byte-swapped before use (LongSwap for longs, IntSwap for words) — a missed swap reads a wildly wrong offset and faults; this is THE defining hazard of the foreign-endian format.
- The data-offset in a ref entry is 3 bytes (not 4) — it is read as {attr:byte, dataOff:3} and the attr byte must be masked off before using the offset.
- Type/ref counts on disk are stored as count-MINUS-1 (Mac convention) — iterating count without the +1 misses the last entry (the @fudge1 'go around again' branch handles the boundary).
- The fork is OPENED and CLOSED per call (map not cached) — the header comment notes caching the map would speed repeated calls, but the frugal version must close on every exit path (including every error) to avoid a leaked refNum.
- Reads are CHUNKED (32 type entries / 16 ref entries at a time) to bound the scratch buffer — the loop must re-read the next chunk and adjust the remaining-count, not assume the whole list fits.
- The resource ID is itself swapped on entry (IntSwap theRezID) because it is compared against on-disk big-endian IDs.

## EVIDENCE
MacRez.asm: ResourceHeader/ResourceMapHeader/ResourceTypeItem/ResourceRefList RECORDs; GetTheHeader (read 16 + FixResourceHeader/LongSwap x4); FindRefList (read map header + IntSwap + walk type list, MatchTypeList, 256-byte chunks); FindRezData (walk ref list, MatchRefList, 16 at a time, 3-byte data offset); LoadThisRez (longSwap size + NewHandle + ReadRezDataLong); LongSwap/IntSwap/LongSwapXY macros. Mensch 5/22/90 header explicitly documents the big-endian hazard. Recognized as UNIQUE (no prior entry reads the MAC rfork format).

## PROVENANCE
GS/OS 6.0.1 Teach MacRez.asm (ReadResource + the Mac-rfork RECORDs + swap macros) — Apple, Jim Mensch. occ. 1.

## SIGNATURE
ReadResource(rezType:4chars, rezID:word, fileName) -> handle: open fork; read 16-byte ResourceHeader {offData,offMap,lenData,lenMap} (LongSwap each); seek map, read 28-byte MapHeader (IntSwap attr/offTypeList/offNameList); walk the type list matching rezType (8-byte entries, read in 256-byte chunks); walk that type's ref list matching rezID (12-byte entries, 16 at a time); from the found ref's 3-byte data-offset, seek the data area, read the 4-byte length + that many bytes into a NewHandle. Big-endian swap macros LongSwap/IntSwap/LongSwapXY throughout.
