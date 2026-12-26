# prim.system.mm_handle_model — CANONICAL SPEC (relocatable handle/block model: master list + owner-ID partition)

**CANONICAL PRIMITIVE:** `prim.system.mm_handle_model`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS / IIgs Memory Manager (Tool Set #2). Owned-redrawn.

## ALGORITHM (language-neutral)

A handle is a stable pointer-to-a-pointer: callers hold the address of a 20-byte HANDLE RECORD whose first field is the block's CURRENT address. The manager may relocate the block (compaction) and rewrite that addr field WITHOUT invalidating the caller's handle — the indirection is the whole point. Each handle records its block's attributes (movability/lockedness/purge-level/placement constraints), an owner-ID (so DisposeAll reclaims every block of a quitting program), the size, and prev/next links into a doubly-linked master list ordered by memory address per bank. Allocation walks the per-bank free roots; the LastLow/LastHighHandle cursors cache the most-recently-found low/high handle so the next Search resumes near it. Three list heads partition handles by state: MemList (live), PurgeList (purged-reservable), FreeList (recycled handle records).

## DATA MODEL

HANDLE = {addr:long@0, attr:word@4, owner:word@6, size:long@8, prev:long@12, next:long@16}; HSize=20. Attr: locked $8000 | fixed $4000 | system $2000 | isHandleBlock $1000 | purgeLevel(2b) | noCross | noSpec | pageAlign | fixedAddr | fixedBank. Globals (bank $E1): MemList/PurgeList/FreeList heads; per-bank roots MemE0/MemE1/Mem01/Mem02/MemFF; NumBanks (RAM census); LastLowHandle/LastHighHandle cursors; FirstOOMPtr.

## INVARIANTS

- A handle's IDENTITY is stable across relocation; only addr@0 changes (the system-wide compat invariant).
- owner-ID partitions the heap: DisposeAll(id) reclaims EXACTLY that id's blocks; HandleID $F0FF (manager create-ID), SaveID $00FF (survives hard reset), BusyID $0000 (non-existent RAM).
- the master list is address-ordered per bank (prev toward lower addresses) so the slide compactor walks monotonically.
- LastLow/LastHighHandle are a CACHE: every disposer calls CheckRecent to invalidate a stale cursor (Steve Glass 30-Aug-88).
- attr placement bits are HARD constraints (noCross/fixedAddr/fixedBank/pageAlign).

## EVIDENCE

mm.equates.asm Hndl_* offsets + HSize=20, Attr_* masks, the MemList/PurgeList/FreeList + per-bank roots, the LastLow/HighHandle/FirstOOMPtr globals; mm.asm change-log (SearchUpFast/SearchDownFast cursors + CheckRecent invalidation).

## PROVENANCE

GS/OS / IIgs Memory Manager (Tool Set #2) — Rich Williams (Jan 1986 original); Steven Glass (25-30 Aug 1988 search-cursor + global rework); David A. Lyons (DAL, 6.0.1). occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a C struct + table walkers are the natural implementation form.
