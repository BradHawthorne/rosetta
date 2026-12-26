# prim.system.object_keyed_side_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.object_keyed_side_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The Window Manager's associative SIDE TABLE — hang per-object auxiliary state onto an object you DON'T own (a WindowPtr) without touching that object's record. The state lives in a separate growable array of fixed-32-byte records, each keyed by its owner's pointer; lookup is find-or-create by linear scan on the key, the array auto-grows by a fixed granularity when full (re-dereferencing the moved handle), and delete compacts the survivors. Recovered from GetAuxWindInfo, where the aux record holds a window's saved bank/data-bank registers, resource-app id, the update region + port stashed across BeginUpdate/EndUpdate, the windoid layer, min sizes, and the Desk Manager's NDA struct pointer. The general "extra state for objects I don't own" container.

## ALGORITHM
`GetAuxWindInfo(windowPtr) -> pointer-to-aux-user-record` is find-or-create:
1. `GetAuxPointer` lazily allocates the table on first use: if the WM direct-page slot `AuxInfoHandle` is NIL, `_NewHandle` a block sized `GrowByNWindows*auxWindRecSize+4` and init its 4-byte header to `{capacity=GrowByNWindows, count=0}`. Then dereference the handle to a working pointer (`DerefMyHandle`).
2. Load `count`; if zero, jump straight to the create path. Otherwise LINEAR-SCAN the record array from the first record (`@scan`): compare each record's leading 32-bit key (its stored window pointer) against the target — low word then high word. On a full match, return a pointer to that record's user-visible area (the size word, at key+4).
3. On no match, decide whether to GROW: compare `count` against `capacity`. If `count == capacity` (full), grow — `capacity += GrowByNWindows`, compute `newByteSize = capacity*auxWindRecSize + 4` (the `+4` is the header; a dated source fix), `_SetHandleSize`, then RE-DEREFERENCE (`DerefMyHandle`) because the movable block may have relocated.
4. APPEND: increment and store `count`; the new zero-based index = old count; byte offset = `index * auxWindRecSize` (via `_Multiply`); `result = base + offset`, then skip the 4-byte header (`+4`) to land on the key slot and write `windowPtr` as the key, then skip 4 more to the user area, zero the user-visible bytes, and stamp the leading size word = `auxWindUserSize`. Return that user pointer.

`KillAuxInfoRecord(windowPtr)` (a subroutine, WM direct page in D): `GetAuxPointer`, then the same key linear-scan; on a hit (`@foundIt`) `_GetHandleSize`, then `_BlockMove` the trailing records DOWN over the found slot (compact/squish) and decrement `count`. No-op if the key is absent or the table is empty; `capacity` is never shrunk.

## DATA MODEL
- `AuxInfoHandle` (Window Manager direct-page slot): a Memory-Manager handle to one block:
  - `+000` capacity — number of aux records that will FIT in the current handle
  - `+002` count — number of aux records actually present
  - `+004` first record, then contiguous fixed-stride records
- record (`auxWindRecSize = 28+4 = 32` bytes; the `+4` is the inline key, `auxWindUserSize = 28` is the user-visible area). Relative to the returned user pointer:
  - `-004` window pointer — the KEY (4 bytes; precedes the returned pointer)
  - `+000` size in bytes (user-visible record-size word = `auxWindUserSize`)
  - `+002` bank register (low byte of the word) · `+004` data (bank) register · `+006` resource-app id
  - `+008` saved update region handle · `+012` saved port (for EndUpdate)
  - `+016` window layer (windoid support, LONG) · `+020` min vertical size · `+022` min horizontal size
  - `+024` NDA structure pointer (Desk Manager) · `+028` end (record size)
- `GrowByNWindows = 5` — grow granularity (the in-source comment "10 windows at a time" is stale; the equate is 5).
- The returned pointer aims at the user area (size word); the key sits at `returned-4`; the array header (capacity, count) sits at `base+0`.

## INVARIANTS
- KEYED BY THE OBJECT'S OWN POINTER: each record carries the `WindowPtr` inline as its leading 4-byte key, and lookup is a find-or-create linear scan comparing the full 32-bit key — the window record itself is NEVER touched (pure side storage for state the manager attaches to objects it does not own). [channel: input (key) -> output (record ptr)]
- LAZY FIRST-TOUCH ALLOCATION: the table handle does not exist until the first `GetAuxWindInfo`; `GetAuxPointer` `_NewHandle`s it and initializes `{capacity, count}` on first touch, so the cost is paid only when auxiliary state is actually requested. [channel: side-effect (heap)]
- GROW-THEN-RE-DEREF: when `count == capacity`, capacity grows by `GrowByNWindows` and `_SetHandleSize` may RELOCATE the movable block, so the working pointer is re-dereferenced (`DerefMyHandle`) after the resize before any store — a stale pre-resize pointer is a bug (the `mm_handle_model` indirection-stability contract). [channel: internal]
- EXPLICIT HEADER-OFFSET ARITHMETIC: the 4-byte block header (capacity, count) is skipped in TWO independent places, and the two `+4` terms are distinct — they are NOT the same correction. (a) APPEND OFFSET: a new record's byte offset from the block base is `4 (header) + index*auxWindRecSize`; the `+4` is applied by the `IncResultBy4` helper after `result = base + index*auxWindRecSize`, landing on the record's key slot, and this term was ALWAYS present. (b) GROW SIZE: the grow-path handle-size calc is `capacity*auxWindRecSize + 4` passed to `_SetHandleSize`; that trailing `+4` was the dated source correction (28-Feb-91: "Oops, I forgot to add 4 for the header stuff" — the expanded handle was being sized 4 bytes short and trashing memory). The dated fix belongs to the grow-SIZE calc, NOT to the record-offset formula (which already had its own `+4` via `IncResultBy4`), so both `+4` terms must always be accounted for. [channel: internal]
- FRESH RECORD ZEROED, SIZE WORD STAMPED: on create the user-visible area is cleared and the leading size word set to `auxWindUserSize`, so a newly-attached record reads as well-formed empty state. [channel: side-effect (record init)]
- DELETE COMPACTS, PRESERVING DENSITY: `KillAuxInfoRecord` `_BlockMove`s the trailing records down over the removed slot and decrements `count` (capacity is NOT shrunk), keeping the array contiguous so the `index*stride` random-access stays valid for the survivors. [channel: side-effect (record layout)]

## IMPROVEMENT
none

## EVIDENCE
`GSToolbox/WindMgr/NewCalls.asm`, `GetAuxWindInfo proc export` ($630E, added 19-Jan-91 Dave Lyons): the record-layout header comment (the `+000` capacity / `+002` count / `+004` first-record block; the `-004` window-pointer key + per-field record) and the equates `auxWindRecSize equ 28+4`, `auxWindUserSize equ 28`, `GrowByNWindows equ 5`. `@scan` is the key linear search (`lda [<myPtr],y / cmp <windPtr` low then `cmp <windPtr+2` high; `@tryNext` advances by `#auxWindRecSize`; `dex / bne @scan`). `@noMatch` grow test compares count to capacity (`lda [<myPtr],y` vs `cmp [<myPtr]`), then `adc #GrowByNWindows`, `_Multiply` for the byte size, the dated `adc #4` header fix (28-Feb-91), and `_SetHandleSize`. `GetAuxPointer` does the lazy `_NewHandle` + `{capacity,count}` init; `DerefMyHandle` re-fetches `myPtr` from the handle after any grow. Record init = the `@clear` zero loop (`ldy #auxWindUserSize-2`, dated 3-Mar-91 fix) + size-word store. `KillAuxInfoRecord` (added 20-Jan-91): `@scan` key search, `@foundIt` uses `_GetHandleSize` + `_BlockMove` to squish the tail down and then decrements the entry count. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against NewCalls.asm.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (`GSToolbox/WindMgr/NewCalls.asm`, `GetAuxWindInfo` / `KillAuxInfoRecord` / `GetAuxPointer` / `DerefMyHandle`). Dave Lyons (DAL), Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `growable_handle_array` (the append + grow-by-N + re-deref record-vector substrate this reuses), `parallel_handle_registry` (sibling side-storage keyed by shared INDEX, not by object pointer), `mm_handle_model` (the re-deref-after-resize indirection-stability contract).
