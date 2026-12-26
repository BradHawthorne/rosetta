## `prim.io.typed_blob_store`  (level: structural · form: spec-only)
### The count-prefixed growable typed-record table + serialization.

**Distinct from siblings**: this is the Scrap Manager's *reason to exist* — the
inter-app transfer model. No existing entry captures a count-prefixed, grow-by-append typed-record table
WITH a placeholder-handle file-serialization contract. (`resource_store` is a sorted indexed rfork map —
a different shape; this is a small linear-search clipboard table.)

### LAYER-1 CANONICAL SPEC
- **ALGORITHM**: a **handle to a count-prefixed array of fixed-size typed records**. Layout: `[count:word]`
  then `count` × `ScrapRecord{ type:word, size:long, handle:long }` (10 bytes). Operations:
  - **find-by-type** (`FindThisType`): linear scan comparing each record's `type` word to the key; return
    carry-clear + the byte OFFSET of the found record (or carry-set = not present). Index/offset math:
    `recPtr = tablePtr + offset`, `offset = 2 + idx*ScrapRecSize`.
  - **append-type** (PutScrap AddThisType): `_GetHandleSize` → `_SetHandleSize old+ScrapRecSize` (grow the
    table handle), bump `[count]`, write the new `{type, size=0, freshZeroHandle}` record at the tail.
  - **append-data** (PutScrap FoundType): grow the *value* handle `_SetHandleSize old+srcLen`, `_BlockMove`
    src → derefDest+oldSize, update the record's `size` field.
  - **copy-out** (GetScrap): `_SetHandleSize` user handle to scrap size, `_HandToHand` copy; or hand back the
    handle directly (GetScrapHandle) / just the size (GetScrapSize) / index-th record (GetIndScrap blits the
    10-byte record into a caller buffer).
- **DATA MODEL**: in: a type key (word) + {ptr,len} or a user handle. out: a record / handle / size / the
  10-byte record image. The whole table is ONE growable MM handle; each value is its OWN handle referenced
  by the record. `FirstScrapHandle` (in the WAP) → the table handle.
- **INVARIANTS**: `[count]` is authoritative (search/iterate bound); records are contiguous fixed-stride;
  type is the unique key (find-or-append, never duplicate types); growing the table handle may MOVE it →
  re-deref after every `_SetHandleSize`. A zero-size fresh handle is the empty-value
  placeholder. The supported type vocabulary is OPEN/extensible (text $0000, pict $0001, sound $0002,
  teStyle $0064, icon $4945, mask $8001, color $8002 + TN#99 supplemental — high bit = "private/extended").
- **EVIDENCE**: scrap.asm `o_ScrapType/o_ScrapSize/o_ScrapHandle/ScrapRecSize=10`, `FindThisType` linear
  scan, PutScrap AddThisType (`adc #ScrapRecSize` grow + `inc [ScrapTablePtr]` count bump), GetIndScrap
  (`dec a / cmp [count] / multiply-by-stride / _BlockMove 10`), the type-constant block + TN#99 reference.
- **PROVENANCE**: GS/OS 6.0.1 Scrap Mgr (Steven Glass, Dan Hitchens, Harry Yee, Dave Lyons). Owned-redrawn;
  no Apple code copied. (The model — typed multi-format clipboard — is the classic inter-app transfer contract.)

### LAYER-2 impl: `form: spec-only` (structural data model; C impl on demand when you own the clipboard)
