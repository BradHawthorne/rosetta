# prim.system.typed_id_allocator — CANONICAL SPEC (bitfield-partitioned typed-ID allocator)

**CANONICAL PRIMITIVE:** `prim.system.typed_id_allocator`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> Source-input distillation of the GS/OS 6.0.1 Misc Toolset ID Tag Manager (GetNewID/DeleteID/
> StatusID, RBM/SEG). Owned-redrawn. The system that MINTS GS/OS user-IDs: a 16-bit ID is partitioned
> into Type/Aux/Main bitfields; allocation hands out the LOWEST FREE Main value within a requested
> Type, over a growable handle-backed list, with reserved types rejected. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The ID is a packed 16-bit value: bits 15-12 = TYPE (0=MemoryMgr, 1=Application, 2=ControllingProgram,
3=ProDOS, 5=DeskAcc, 6=RTL, 8=Firmware, A=SetupFile, ...), bits 11-8 = AUX (caller's, NOT managed —
preserved through), bits 7-0 = MAIN (the unique-within-type counter the allocator assigns).

ALLOCATE (GetNewID(requestedType)): grow the backing handle by one word (the list is a flat array of
assigned IDs stored in a Memory-Manager handle, sized by GetHandleSize). Reject reserved types
($4000/$7000/$9000 — used system-wide without reservation, so the allocator refuses to own them).
Starting at Main=1, scan the list for `(listEntry & $F0FF) == (Type|Main)`; if found, increment Main and
rescan (bounded by the current count); the first Main NOT present is the allocation. OR the caller's AUX
back in, append the new (Type|Aux|Main) to the list, return it. If Main overflows the byte
(idTagNtAvlErr), shrink the handle back (the grow is rolled back on failure).

DELETE (DeleteID(id)): mask to Type|Main, linear-search the list, and COMPACT (slide the tail down over
the slot), then shrink the handle by the deleted span. STATUS (StatusID(id)): linear-search Type|Main;
found = active (no error), miss = idTagNtAvlErr. Only Type and Main are kept in the list (AUX and a
zero-Main are not stored), bounding the list to 15*255 = 3825 IDs (7650 bytes).

## DATA MODEL

- ID: 16-bit `{ Type:4 (15-12), Aux:4 (11-8), Main:8 (7-0) }`.
- the list: a flat WORD array of assigned (Type|Main) values in an MM handle (MThandle), grown/shrunk via
  Set/GetHandleSize; dereferenced (MTderef) to a DP pointer for `[taglist],y` indexed access.
- reserved types: $4000, $7000, $9000 (rejected); Types 4/7/9/A-F also not MINTED here per the spec
  (managed elsewhere).

## INVARIANTS

- the Main field is allocated as the LOWEST free value within the Type (a linear free-scan with rescan),
  so freed IDs are reused — IDs are dense per type, bounded to 255 Mains per Type.
- AUX is caller-owned and PASSED THROUGH (stored only as part of the returned ID, not used to key the
  list) — the list keys on Type|Main only ($F0FF mask).
- reserved types ($4000/$7000/$9000) are REJECTED (the 13-Nov-88 SEG fix: stop managing IDs that the
  system uses without reserving) — requesting them is badInputErr.
- the handle grow on allocate is ROLLED BACK on overflow (the list never grows for a failed alloc).
- delete COMPACTS the list (no tombstones) and shrinks the handle — the list stays dense.
- a zero Main is invalid/not stored (the search ignores it), so the list never holds a placeholder.

## EVIDENCE

misc.tools.asm GetNewID: the `and #$F000 / cmp #$4000.../$7000/$9000 / beq NoCanDo` reserved-type guard;
GetMTHandleSize/+2/SetMTHandleSize grow; MTderef to taglist; the `FindLast: lda [taglist],y / and #$F0FF
/ cmp SrchTag / beq SameTag` free-scan with `inc SrchTag` rescan; the `ora UserTag` AUX re-merge; the
TagError rollback `dec a dec a / SetMTHandleSize`. DeleteID: the `[taglist],y and #$F0FF cmp IDtag` search
+ the `move remaining list down` compaction + `sbc DeleteCnt` shrink. StatusID: the same search returning
idTagNtAvlErr on miss. The ID bitfield diagram + the 13-Nov-88 SEG reserved-type change-log attach.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm GetNewID/DeleteID/StatusID — Ray Montagne (RBM, original ID
Tag Manager 1986), Steven Glass (SEG, reserved-type reject + Hlock removal 13-Nov-88). (C) Apple
1985-1988. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a typed-ID allocator {partition(type/aux/main), lowest-free-main-per-type, growable-list,
reserved-reject, compacting-delete}. A direct consumer is any userID minting for new apps/RTLs;
the Type partition is the link to the Memory Mgr owner-ID model (mm_handle_model).
