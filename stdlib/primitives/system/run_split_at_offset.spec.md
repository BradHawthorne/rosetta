# prim.system.run_split_at_offset — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.run_split_at_offset`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit, super-array run structure). No Apple code copied.
> ROLE: Insert-at-offset on a run-length interval list. A "super" array stores a document's style/line attributes as a sequence of variable-length RUNS — each run = {length (chars), 4-byte payload}, with run START offsets held only IMPLICITLY as the running sum of preceding lengths. To make an offset a run BOUNDARY (so an attribute can change there), the covering run is split in two: the covered run's length shrinks to (offset − runStart) and a freshly materialized run of the remainder inherits a copy of the same payload. The hard part — and the bulk of the routine — is finding a physical slot for the second run: reuse an adjacent tombstone, else compact tombstones, else grow the block one tier or fork a new block, else roll the whole edit back on out-of-memory.

## ALGORITHM
Entry `InsertSuperItem` takes the current global `TextOffset` and the target super array (LineSuper or StyleSuper of the TERecord).

1. LOCATE (`FindSuperInfo`): resolve which run covers `TextOffset`, yielding `SuperStart` (that run's implicit start offset, reconstructed by summing lengths outward from the cached anchor — forward via `FindSuperForward`, backward via `FindSuperBackward`), `SuperLength` (its stored length), and `cachedIndex` (its byte slot inside the current block).
2. FIRST-PIECE LENGTH: `SuperLength := TextOffset − SuperStart` (`subl TextOffset,SuperStart,SuperLength`). This is the character count that stays with the covered run — everything before the split point.
3. RE-ANCHOR THE CACHE: advance `cachedTextOffset` by `SuperLength`, so the cache now names the split point = the start of the run about to be created.
4. FIND A SLOT for the second piece:
   - FAST PATH — if the physically next slot is a tombstone (its length word is negative) and we are not at the block's `SuperMaxIndex` end, fall straight into `insertIt` and overwrite that tombstone.
   - `mustSearch` — scan the block from its first item toward the current slot for any tombstone; on a hit, `copyAndFreeItem`-compact the live runs so a free slot lands immediately after the current run, recompute `cachedIndex`, then `insertIt`.
   - `searchAfter` — scan from the block end back toward the current slot for a tombstone; on a hit, shift the intervening runs down by one slot to open the adjacent slot, then `insertIt`.
   - `mustExtend` — no tombstone anywhere in the block:
     - GROW ONE TIER (`doSmallToMedium` / `doMediumToLarge` → `resizeIt`): bump `itemsPerBlock` to the next size, `SetHandleSize` the block, tombstone the newly grown tail, BlockMove the tail runs to their new home, then `insertIt`.
     - FORK A BLOCK (`addNewHandle`, when the block is already the largest tier): reduce the covered run to `SuperLength`, stash its payload, `SubLengthFromBlock`, `InsertSuperHandle` to add a fresh block to the doubly-linked list, and distribute the overflow runs across the boundary (`@setFirstItem` / `@putInOldBlock`), keeping each block's `textLength` correct via `SubLengthFromBlock`/`AddLengthToBlock`.
5. WRITE THE SPLIT (`insertIt`): new run length = oldLength − `SuperLength` (chars after the split); write it into the next slot; set the covered run's length to `SuperLength` (first piece); copy the covered run's 4-byte `SuperData` verbatim into the next slot (both halves carry the SAME payload); advance `cachedIndex` to the new run. Return carry clear.
6. ROLLBACK (`memoryError`): if a grow/fork fails to allocate, subtract `SuperLength` back out of `cachedTextOffset` and restore `SuperLength` from the (still-unmodified) covered run, then return carry set with the Memory Manager error in X — the run list is left byte-for-byte as it was entered.

## DATA MODEL
- SUPER ITEM (`SuperItemSize = 8`, assemble-time-asserted): `{ length : 4 bytes ; SuperData : 4 bytes }`. `length` = the run's character span; a negative length (high word `$FFFF`) marks a TOMBSTONE (free slot). `SuperData` is the run's attribute payload — the style-run offset for StyleSuper, `{LineHeight, LineAscent}` for LineSuper.
- SUPER BLOCK (`SuperBlock`): header `{ nextHandle, prevHandle, textLength, reserved }` (16 bytes) followed by a packed array of super items. `textLength` = sum of the (non-tombstone) run lengths in this block. Blocks form a doubly-linked list.
- SUPER HANDLE (`SuperHandle`, one per attribute stream — LineSuper and StyleSuper): `{ cachedHandle, cachedTextOffset, cachedIndex, itemsPerBlock }`. The `cached*` triple is a locality cursor — the block/offset/slot of the last-touched run, so a nearby lookup walks only a few items. `itemsPerBlock` is the current tier: `ItemsInSmallBlock=32`, `ItemsInMediumBlock=256`, `ItemsInLargeBlock=1024`.
- IMPLICIT STARTS: run start offsets are NEVER stored. `start(run_i) = Σ length(run_j), j<i`, accumulated outward from the cache anchor. This is why a split may only touch the covered run's length and add one new length — any other stored length that changed would silently shift every downstream run's start.

## INVARIANTS
- LENGTH CONSERVATION: firstPieceLen + secondPieceLen = oldRunLen. The split inserts a boundary, never characters, so the total span the run covered is unchanged. [channel: internal]
- PAYLOAD INHERITANCE: the new second run receives a verbatim copy of the covered run's 4-byte `SuperData`; a split creates an addressable boundary but does NOT alter the attribute — re-styling is a separate write after the split. [channel: side-effect]
- ONLY-TWO-LENGTHS-TOUCHED: because starts are implicit sums, the operation mutates exactly the covered run's length (→ firstPieceLen) and writes one new length (secondPieceLen); no other stored length is read-modified, so every downstream run's derived start is preserved. [channel: internal]
- BLOCK textLength STABLE ON A SAME-BLOCK SPLIT: with lengths conserved, the block's character total is invariant, so `textLength` is only adjusted when runs physically MOVE across a block boundary (`SubLengthFromBlock`/`AddLengthToBlock` keep each block's `textLength` equal to the sum of its live runs). [channel: internal]
- CACHE STAYS VALID: `cachedTextOffset` is advanced by firstPieceLen and `cachedIndex` by one slot in lock-step, so on exit the cache names the newly created second run at its true start offset. [channel: internal]
- TOMBSTONE REUSE BEFORE GROWTH: deleted slots carry a negative length so a `bmi` scan finds them; the routine prefers reusing/compacting a tombstone over allocating, and every growth path re-tombstones the fresh tail so the free-slot invariant holds. [channel: internal]
- TRANSACTIONAL ROLLBACK ON OOM: a failed tier-grow or block-fork undoes the `cachedTextOffset` advance and restores `SuperLength` from the untouched covered run, returning the Memory Manager error with the structure unchanged. [channel: error]
- SuperItemSize == 8 IS LOAD-BEARING: the source asserts it at assemble time (`IF SuperItemSize <> 8 ... AERROR`) and hard-codes the single 4-byte `SuperData` copy; the primitive is specified for an 8-byte item (4 length + 4 payload). [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
TextEdit `super.aii`, source-verified (labels, not line numbers — the file is CR-terminated):
- `InsertSuperItem PROC`: the `IF SuperItemSize <> 8 ... AERROR` guard; `jsr FindSuperInfo`; `subl TextOffset,SuperStart,SuperLength` (first-piece length = TextOffset − SuperStart); the `cachedTextOffset += SuperLength` re-anchor; the fast-path tombstone test (`adc #SuperItemSize+2 / cpy SuperMaxIndex / beq mustSearch` then `lda [TempPtr],y / bpl mustSearch`).
- `insertIt`: `MemoryPtr = TempPtr + SuperItemSize` (the next slot); new length = old − `SuperLength` written to `[MemoryPtr],y`; covered run set to `SuperLength`; the two-word `SuperData` copy ("Rely on SuperData being four bytes"); `cachedIndex += SuperItemSize`.
- `mustSearch` / `searchAfter`: forward-then-backward tombstone scans — `mustSearch` walks FORWARD from `SuperBlock.RecordSize+2` toward the current slot, testing each length's high word with `bmi @foundIt`; `searchAfter` walks BACKWARD from `SuperMaxIndex` toward the slot, falling through on a negative length (`bpl @loop`, no explicit `bmi @foundIt`). On a hit both `copyAndFreeItem`-compact the live runs — `mustSearch` advancing the destination via `AddEightToDestPtr`, `searchAfter` sliding the runs down one slot — then `brl insertIt`.
- `mustExtend` → `doSmallToMedium`/`doMediumToLarge`/`resizeIt` (tier bump via `itemsPerBlock` + `SetHandleSize` + re-tombstone + `BlockMove`) and `addNewHandle` (payload stash, `SubLengthFromBlock`, `InsertSuperHandle`, `@setFirstItem`/`@putInOldBlock` cross-block distribution).
- `memoryError`: reverses the `cachedTextOffset` advance and reloads `SuperLength` from the covered run, `sec / rts`.
- Structure facts: `GlobalRecords` (`SuperHandle {cachedHandle, cachedTextOffset, cachedIndex, itemsPerBlock}`, `SuperBlock {nextHandle, prevHandle, textLength, reserved, firstItem}`); `GlobalEquates` (`SuperItemSize equ 8`; `ItemsInSmallBlock 32` / `Medium 256` / `Large 1024`); tombstone `$FFFF` fill in `ClearSuperCachedHandle`; the negative-length skip (`bmi`) in `FindSuperForward`/`FindSuperBackward`; `subl A,B,C ⇒ C = A − B` (`TextEdit.macros`). Consumed by `InsertSuperItem`'s caller in the same file that also drives `AddAtSuperItem`/re-styling. Cross-ref inverse: `RemoveSuperSelection` (run-range delete). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-verified against `super.aii`.)

## PROVENANCE
GS/OS 6.0.1 TextEdit (GSTextEdit v1.0, `super.aii`, `InsertSuperItem`). Apple Computer, Inc. 1988-89 (Dave Good). occ. 1 (NEW; the run-length interval list's insert-at-offset SPLIT — bisect the covering run and materialize the remainder with an inherited payload, over a tombstone-reusing / tier-growing / block-forking unrolled block array — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass did not descend into the super-array structure). Cross-refs: `prim.system.run_range_delete` (`RemoveSuperSelection`, the inverse span delete), `prim.system.super_chunked_record_array` (the small/medium/large tombstoned block substrate this split lives in — the folded-canonical container that absorbed the former `unrolled_block_list_tiered` view), `FindSuperInfo` (the cached forward/backward run locator this split calls).
