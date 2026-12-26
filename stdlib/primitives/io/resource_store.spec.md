# prim.io.resource_store — CANONICAL SPEC (3-tier typed-keyed resource-fork store: disk header -> map -> sorted index)

**CANONICAL PRIMITIVE:** `prim.io.resource_store`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Resource Manager file/map/index format. Owned-redrawn.
> THE rfork-mint seam (theme/Appearance deploy). USES `prim.system.sorted_index_bsearch`.

## ALGORITHM (language-neutral)

A resource file = a data fork (ignored) + a resource fork holding [header | resource blobs | map]. Header (rFileVersion, rFileToMap, rFileMapSize) locates the map. The map = a directory: a fixed prefix + a free-list of reusable file BLOCK extents + a SORTED index of (type,ID)->{file-offset,size,attrs,in-mem handle}. Open builds an in-memory map mirroring the disk map; lookups binary-search the index; a blob loads lazily (resHandle NIL until LoadResource pulls it; resPreLoad forces eager). Writes set resChanged/mapChanged; UpdateResourceFile re-packs (allocating from the free-list, growing the fork + rewriting header/map) and clears the dirty bits. Multiple open files chain via mapNext; a search depth (appFileDepth) walks the chain so a later file shadows an earlier (the file-stack).

## DATA MODEL

on-disk header: rFileVersion(L) rFileToMap(L) rFileMapSize(L) rFileMemo(L). in-memory map: mapNext(L) mapFlag(W; mapChanged=$0002) mapOffset(L) mapSize(L) mapToIndex(W) mapFileNum(W) mapID(W) mapIndexSize(L) mapIndexUsed(L) mapFreeListSize(W) mapFreeListUsed(W) + free-list + sorted index. index record: resType(W) resID(L) resOffset(L) resAttr(W) resSize(L) resHandle(L). Keys: (type WORD, ID LONG).

## INVARIANTS

- the index is sorted by (type,ID) (binary search + ordered insert depend on it).
- EOF must be extended (and the block physically written) BEFORE the map references new space (21-Jan-89 disk-full: write-on-allocate; keep spare free records so a map-grow during a map-grow can't deadlock).
- a NIL handle = bits 8-23 zero (page-0 reserved) — fast 2-instruction NIL test.
- type=0 AND ID=0 are ILLEGAL (resInvalidTypeOrID, DAL).
- map marked dirty on EVERY mutating op incl. SetResourceAttr/SetResourceID.

## EVIDENCE

the map/index/header equate blocks (rFile*, map*, res*) + the resFileTemplate initializer + UpdateResourceFile/@fixupHeader relocate-and-rewrite path; the dense dated bug-log is the invariant source.

## PROVENANCE

GS/OS 6.0.1 Resource Manager file/map/index format — Dan Oliver (architect); SS; DAL (6.0.1). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a C/asm writer on demand (the owned writer feeds the rfork minter; the reader stays delegated initially).

---
