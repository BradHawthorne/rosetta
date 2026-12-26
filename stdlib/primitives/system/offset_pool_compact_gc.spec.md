# prim.system.offset_pool_compact_gc — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.offset_pool_compact_gc`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit). No Apple code copied.
> ROLE: A compacting garbage collector for a pool of fixed-size records that are shared and referenced BY BYTE-OFFSET from a SEPARATE index structure. TextEdit's style pool (`StyleList`) holds packed `TEStyle` records; the `StyleSuper` index chain stores, per run, the byte-offset of the `TEStyle` it uses (many runs can share one record). A record no super-item points at is garbage. The GC strips trailing dead records, swaps live records from the end into interior holes, rewrites EVERY index reference to each moved record, then shrinks the pool handle back to the Memory Manager. The two-structure split (dense pool + offset index) is what makes it a GC rather than a plain array-shift: relocation must be reflected back into the referrers.

## ALGORITHM
Runs from `TECompactRecord`, which first `CompactSuperHandle`s the LineSuper and StyleSuper chains, then calls `CompactStyleList`. `CompactStyleList`:

1. **In-use guard.** If the record being compacted equals `RecordInUse`, return immediately (`rts`) — never relocate records the active editor holds live offsets into.
2. **Setup.** Point at the StyleSuper super-record, snapshot the first super-block handle as `FirstHandle`, read `SuperMaxIndex` (per-block item ceiling). `MoveLength` = `GetHandleSize(StyleList) - 4` (drop the 4-byte terminator) = one-past-last record.
3. **Phase 1 — trailing strip (scan backward).** Set `TextStyleOffset = MoveLength - TEStyle.RecordSize` (offset of the last record). `LookForStyle(TextStyleOffset)`: if NOT referenced, set `MoveLength = TextStyleOffset` and repeat (drop the dead tail record). Stop as soon as a referenced record is hit — `MoveLength` now = one-past-last-LIVE.
4. **Phase 2 — forward hole-fill (scan forward from offset 0).** For each `TextStyleOffset`: `LookForStyle` — if referenced, advance to the next record. If NOT referenced it is a hole: decrement `MoveLength` by one record; if the hole IS the last record (`TextStyleOffset == MoveLength`) we are done; otherwise `SwapOutTheStyle` pulls the end record into the hole. Advance `TextStyleOffset += TEStyle.RecordSize`; when it meets `MoveLength`, done.
5. **resizeList.** `SetHandleSize(StyleList) = MoveLength + 4`, deref, and write a long terminator at the new end — the reclaimed tail returns to the Memory Manager. Restore all saved scratch and `rts`.

`LookForStyle(offset)` — reference test: walk the FirstHandle → `MoveToNextHandle` block chain; per 8-byte item (items begin at `SuperBlock.RecordSize`, stride `SuperItemSize`, scanned while the byte-offset stays below `SuperMaxIndex`): read the status word = the `length` long's high word at item+2 (`SuperBlock.RecordSize+2`); if negative (`bmi`) the slot is free — skip; else compare the item's stored 32-bit `data` offset (item+4) to `offset`; equal ⇒ found (`clc`). Chain exhausted ⇒ not found (`sec`).

`SwapOutTheStyle` — relocate + re-point: (a) walk EVERY super-item, and for each whose stored offset == `MoveLength` (the end record) overwrite it with `TextStyleOffset` (the hole) — all shared referrers are re-pointed, free slots skipped; (b) physically copy `TEStyle.RecordSize` bytes from `base+MoveLength` to `base+TextStyleOffset` (backward word copy); (c) re-run the Phase-1 trailing strip from the new `MoveLength` (a swap can expose fresh trailing dead records), preserving `TextStyleOffset` across the strip via push/pull.

## DATA MODEL
- **Pool — `StyleList`:** a Memory Manager handle holding a packed array of `TEStyle` records (each `TEStyle.RecordSize` bytes) followed by a 4-byte terminator. Records are shared: distinct runs may reference one record.
- **Index — `StyleSuper`:** a chain of super-block handles (`FirstHandle` → `MoveToNextHandle`). Items begin at `SuperBlock.RecordSize` and stride `SuperItemSize` (= 8), scanned while the running byte-offset stays below `SuperMaxIndex`. Each item is the full 8-byte pair `{ length (long) ; data (long) }`: `length` is the text-run span, `data` (at item+4) is the 32-bit BYTE-OFFSET of the referenced `TEStyle` within the pool. The reference test reads the STATUS WORD = the HIGH word of the `length` long at item+2 (`SuperBlock.RecordSize+2`); its SIGN BIT set marks an unused/free slot. The `data` offset is the only linkage to the pool — offsets, not pointers or indices.
- **`MoveLength` (32-bit):** the live boundary — one past the last live record; only ever shrinks.
- **`TextStyleOffset` (32-bit):** the record offset under examination; also reused as scratch inside the trailing-strip loops (saved/restored).
- **`RecordInUse` / `RecordHandle`:** identity guard for the active-edit record.

## INVARIANTS
- POOL + OFFSET-INDEX, NOT ARRAY OF POINTERS: relocation is legal ONLY because every referrer is a byte-offset that gets rewritten when the record moves; the offsets stay valid relative to the (possibly relocated) handle base. [channel: internal]
- IN-USE RECORD IS NEVER COMPACTED: if the target == `RecordInUse` the routine no-ops, because the active editor holds live style offsets that relocation would silently invalidate. [channel: side-effect]
- GARBAGE = UNREFERENCED OFFSET: a record is collectable iff `LookForStyle` finds NO live super-item pointing at its offset; free super-items (the `length` long's high-word sign bit set) do not count as references. [channel: internal]
- TRAILING STRIP BEFORE HOLE-FILL: dead tail records are dropped by shrinking `MoveLength` (no copy) before any swap, and the strip is re-run after every swap so `MoveLength` always equals one-past-last-LIVE. [channel: internal]
- SWAP-FROM-END, O(live) COPIES: interior holes are filled by moving the current end record in — one record copy per hole, never an O(n²) shift of the remaining pool. [channel: internal]
- ALL SHARED REFERRERS RE-POINTED ON MOVE: `SwapOutTheStyle` does not stop at the first match — it rewrites EVERY super-item whose offset equals the moved record's old offset, so shared styles remain correct. [channel: side-effect]
- RECLAIM + RE-TERMINATE: after compaction the pool handle is `SetHandleSize`d to `MoveLength+4` with a fresh long terminator, returning the freed tail to the Memory Manager. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
TextEdit `highlevel.aii`: `TECompactRecord` PROC (Export) drives `CompactSuperHandle` (LineSuper, then StyleSuper) then `jsr CompactStyleList`. `CompactStyleList` PROC (Export): the `RecordInUse`/`RecordHandle` compare-and-`rts` guard; setup via `GetSuperRecordPtr` / `MoveToFirstSuperHandle` / `GetSuperMaxIndex`; `MoveLength = GetHandleSize - 4`; Phase-1 backward strip (`@loop`: `sbc #TEStyle.RecordSize` → `TextStyleOffset`, `jsr LookForStyle`, `bcc checkAll` on referenced); Phase-2 forward fill (`checkAll` `stzl TextStyleOffset`; per-hole `MoveLength -= TEStyle.RecordSize`, `cmp MoveLength`/`@done`, else `jsr SwapOutTheStyle`; `@nextStyle adc #TEStyle.RecordSize`); `resizeList` `SetHandleSize` = `MoveLength+4` + `TerminateTempPtr`. `LookForStyle`: `@blockLoop` at `#SuperBlock.RecordSize+2`, `bmi @nextItem` free-slot skip, compare offset at y+2/y+4 to `TextStyleOffset`, `@foundIt clc`, chain via `MoveToNextHandle`. `SwapOutTheStyle`: match-and-rewrite loop (`cmp MoveLength` → store `TextStyleOffset`), backward `@copyLoop` of `TEStyle.RecordSize` bytes `SourcePtr`→`DestPtr`, and the trailing `@lookLoop` re-strip preserving `TextStyleOffset`. Super-item layout (8-byte `{length long, data long}`; the `length` long's high word at item+2 is the sign-bit status word; stride `SuperItemSize`) cross-checked against `CompactSuperHandle`'s `mainLoop`, which reads that high word via `ldy #2` / `lda [SourcePtr],y` / `bmi @skipDest` and advances items with `AddEightToDestPtr` / `AddEightToSourcePtr` (`SuperItemSize equ 8` in `GlobalEquates`; the same layout `tombstone_compact_sweep.spec.md` cites). (Recovered by the PASS-2 Toolbox DEPTH re-walk; label-verified against CR-terminated source.)

## PROVENANCE
GS/OS 6.0.1 TextEdit (`GSToolbox/TextEdit/highlevel.aii`: `TECompactRecord` / `CompactStyleList` / `LookForStyle` / `SwapOutTheStyle`). Apple 1988-92. occ. 1 (NEW; the offset-indexed style-pool compacting GC, recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass captured the super-handle mechanics but not this pool GC). Cross-refs: `prim.system.object_keyed_side_table` (the complementary pointer-keyed side table), `prim.system.growable_output_handle` (handle grow/reslot idiom), `prim.system.directional_blockmove_matrix` (the general block-move the record copy is a fixed-stride case of).
