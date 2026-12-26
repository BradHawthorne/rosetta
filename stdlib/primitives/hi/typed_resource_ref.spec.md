# prim.hi.typed_resource_ref - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A control (or other resource-aware object) stores each external asset NOT as a raw pointer but as a TYPED REFERENCE: a (refValue:long, refType:2-bits) pair, where refType is held in a small bit-field of the record's moreFlags word and selects how refValue is interpreted:
  0 = POINTER  - refValue is a direct pointer; use as-is.
  1 = HANDLE   - refValue is a memory handle; LOCK it (set bit 15 of the handle's flags), deref to a pointer.
  2 = RESOURCE - refValue is a resource ID; _LoadResource(assetType, id) -> a handle, then treat as HANDLE (lock + deref).
  3 = OFFSET   - (where defined) refValue is an offset into an associated resource.
Resolution is a jump table indexed by (refType * 2): `lda moreFlags; and #mask; (shift); asl; tax; jmp (TypeTable,x)`. Each consumer (icon, title, color-table) carries its OWN 2-bit subfield of moreFlags (bits 0-1 title, 2-3 color, 4-5 icon in the IconButton record) and its OWN resource type ($8001 rIcon, $8006 rPString, $800D rCtlColorTbl).
Because RESOURCE and HANDLE cases LOCK memory, every resolution is paired with a symmetric UNLOCK that re-reads the refType and clears the lock bit (resource handles loaded via _LoadResource are NOT disposed here - the Resource Mgr owns them - they are just unlocked). A NIL refValue means 'use the default' (the control substitutes a built-in default color table / no title).

## DATA MODEL
- typed ref = (refValue: long in the record, refType: 2 bits in moreFlags).
- the resolve returns a POINTER (in A:X) plus, implicitly, whether a later unlock is owed.
- LOCK = `ldy #4; lda [h],y; ora #$8000; sta [h],y`; UNLOCK = the same with `and #$7FFF`.
- per-asset constants: {moreFlags subfield mask+shift, resource type code, default}.

## INVARIANTS
1. resolve and unlock MUST read the SAME refType (the IconButton 10-Dec-91 DAL bug: GetCtlTitle was relied on to leave X=4 so the title-unlock jumped to the RESOURCE arm regardless of refType - a latent corruption when the assumption broke; the fix re-reads moreFlags). So: NEVER infer refType from a side effect; always re-derive it.
2. POINTER refs are never locked, so they must never be unlocked (the jump table's POINTER arm is a no-op pop).
3. RESOURCE refs are loaded by the Resource Mgr and only UNLOCKED here, never disposed (ownership stays with the Resource Mgr / its purge logic).
4. A NIL (0) refValue selects the built-in default and skips load entirely (and must skip the matching unlock).
5. The lock is needed because drawing makes toolbox calls that can move memory (compaction-safe deref).

## EVIDENCE
- IconButton.aii: GetColorPtr/GetIconPtr/GetTitlePtr each do `_GetCtlMoreFlags; and #mask; lsr...; tax; jmp (TypeTable,x)` with TypeTable = {DoPointer, DoHandle, DoResource}; DoResource does `_LoadResource` then falls into DoHandle (lock+deref); the symmetric UnlockColor/UnlockIcon/UnlockTitle clear the lock.
- the 10-Dec-91 DAL comment block in UnlockTitle documents the exact 'inferred X from a side effect' bug -> Invariant 1.
- thermodial.aii GetColorTablePtr: the same (moreFlags bits 0-1 -> pointer/handle/resource $800d).

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/IconButton.aii` (GetColorPtr/GetIconPtr/GetTitlePtr/Unlock*), `thermodial.aii` (GetColorTablePtr).
- Authors: Konstantin Othmer, Harry Yee, Steven Glass, Mensch, Dave Lyons (IconButton); Don Brady, Monte Benaresh, Dave Lyons (Thermodial).
- Leg / piece: GS/OS leg . tb.sysresources . occ.1 (the resolution appears 3x in IconButton + 1x in Thermodial = many call sites)
- Owned-redrawn: re-authored; no Apple code copied.
